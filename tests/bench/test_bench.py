#!/usr/bin/env python3
"""Tests of the benchmark tool itself (tests/bench/run_bench.py). No internet, no private PDFs.

    python3 -m unittest discover -s tests/bench -p 'test_bench.py'

The tests that convert need build/htpd and pdftotext; they are skipped without them.
"""

from __future__ import annotations

import contextlib
import hashlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))

import run_bench as rb  # noqa: E402
import articles as ar  # noqa: E402
import check_markdown as cm  # noqa: E402
import layout_score as ls  # noqa: E402
import table_score as ts  # noqa: E402
import text_score as tx  # noqa: E402
import claude_test as ck  # noqa: E402
import compare_tools as ct  # noqa: E402

CONVERTER = ROOT / "build" / "htpd"
SAMPLE = ROOT / "tests" / "data" / "sample.pdf"
NEEDS_BUILD = unittest.skipUnless(CONVERTER.exists() and shutil.which("pdftotext"), "needs build/htpd and pdftotext")


class Words(unittest.TestCase):
    def test_punctuation_and_hyphens_do_not_make_words(self):
        self.assertEqual(rb.tokens("inter- rupt, 3.3 V"), ["inter", "rupt", "3", "3", "v"])
        self.assertEqual(rb.tokens("inter-rupt"), ["inter", "rupt"])

    def test_non_ascii_symbols_are_words_but_ascii_symbols_are_not(self):
        self.assertEqual(rb.tokens("85 °C ± 2 | a < b"), ["85", "°", "c", "±", "2", "a", "b"])

    def test_ligatures_fold(self):
        self.assertEqual(rb.tokens("ﬁnal"), ["final"])

    def test_marks_stay_inside_words(self):
        self.assertEqual(len(rb.tokens("हिन्दी भाषा")), 2)


class Align(unittest.TestCase):
    def test_identical(self):
        a = "the quick brown fox".split()
        ina, inb = rb.align(a, a)
        self.assertTrue(all(ina) and all(inb))

    def test_missing_and_extra_pieces(self):
        pdf = "a b c d e f g".split()
        got = "a b x y e f g z".split()
        ina, inb = rb.align(pdf, got)
        self.assertEqual(rb.pieces(pdf, ina), [["c", "d"]])
        self.assertEqual(rb.pieces(got, inb), [["x", "y"], ["z"]])

    def test_order_matters(self):
        ina, _ = rb.align("a b c d".split(), "c d a b".split())
        self.assertEqual(sum(ina), 2)

    def test_is_a_longest_common_subsequence(self):
        import itertools
        import random
        rnd = random.Random(1)
        for _ in range(200):
            a = [rnd.choice("abc") for _ in range(rnd.randint(0, 9))]
            b = [rnd.choice("abc") for _ in range(rnd.randint(0, 9))]
            ina, inb = rb.align(a, b)
            ma = [w for w, m in zip(a, ina) if m]
            mb = [w for w, m in zip(b, inb) if m]
            self.assertEqual(ma, mb)
            best = 0
            for r in range(len(a), 0, -1):
                if any(rb.subsequence(list(c), b) for c in itertools.combinations(a, r)):
                    best = r
                    break
            self.assertEqual(len(ma), best)


class Joins(unittest.TestCase):
    def test_a_name_joined_in_the_file_is_the_two_pieces_of_the_pdf(self):
        P = ["ref", "aael", "source", "f64", "title"]
        H = ["ref", "aaelf64", "source", "title"]
        got, n = rb.credit_joins(P, H)
        self.assertEqual((got, n), (["ref", "aaelf64", "source", "title"], 1))

    def test_nothing_is_joined_when_the_pieces_are_found_by_themselves(self):
        P = ["aael", "f64", "x"]
        H = ["aael", "f64", "aaelf64", "x"]
        self.assertEqual(rb.credit_joins(P, H), (P, 0))

    def test_a_word_that_is_not_two_missing_words_is_invented(self):
        P = ["aael", "x"]
        H = ["aaelf64", "x"]
        self.assertEqual(rb.credit_joins(P, H), (P, 0))


class RowsMatch(unittest.TestCase):
    def test_a_name_the_pdf_text_cuts_short_matches_the_whole_name(self):
        pdf = [["vector", "16b", "index", "vlxei16", "vsxei1"]]
        file = [["vector", "16b", "index", "vlxei16", "vsxei16"]]
        self.assertEqual(rb.match_rows(pdf, file), (1, 0))

    def test_the_last_piece_of_a_name_the_file_joined_matches_too(self):
        pdf = [["542", "tprel_page21", "page", "p"]]
        file = [["542", "r_cls_tlsie_adr_gottprel_page21", "page", "p"]]
        self.assertEqual(rb.match_rows(pdf, file), (1, 0))

    def test_a_short_word_must_match_whole(self):
        self.assertEqual(rb.match_rows([["a", "b", "ab"]], [["a", "b", "abc"]]), (0, 1))

    def test_the_order_of_the_words_still_counts(self):
        self.assertEqual(rb.match_rows([["alpha", "betaxx"]], [["betaxxyy", "alpha"]]), (0, 1))


    def test_a_row_with_only_two_cells_of_text_is_never_stray(self):
        file = [["lui", "rd", "x0"], ["a", "b", "c"]]
        self.assertEqual(rb.match_rows([], file, [rb.rich_row("LUI | rd=x0 |  | "), rb.rich_row("a | b | c")]), (0, 1))
        self.assertEqual(rb.match_rows([], file), (0, 2))


class Furniture(unittest.TestCase):
    NOTES = ["  * header, 4 pages: `ACME Manual Rev 1.2`",
             "  * footer, 9 pages, 3 different texts, for example: `Intro | Page 1`"]

    def test_listed_patterns_are_read(self):
        got = rb.removed_furniture(self.NOTES)
        self.assertEqual(got[0], (True, ["acme", "manual", "rev", "#", "#"], False))
        self.assertEqual(got[1], (False, ["intro", "page", "#"], True))

    def test_strip_takes_the_header_once_and_only_in_the_band(self):
        pats = [(True, ["acme", "manual", "rev", "#", "#"])]
        page = [rb.tokens("ACME Manual Rev 1.2"), rb.tokens("text"), rb.tokens("ACME Manual Rev 1.2")]
        out, n = rb.strip_furniture(page, pats)
        self.assertEqual(n, 1)
        self.assertEqual(out[0], [])
        self.assertEqual(out[2], ["acme", "manual", "rev", "1", "2"])  # the second one is not removed

    def test_a_page_number_must_be_a_whole_line(self):
        pats = [(False, ["#"])]
        out, n = rb.strip_furniture([rb.tokens("text"), rb.tokens("see section 4")], pats)
        self.assertEqual(n, 0)
        self.assertEqual(out[1], ["see", "section", "4"])
        out, n = rb.strip_furniture([rb.tokens("see section 4"), rb.tokens("7")], pats)
        self.assertEqual((n, out[0], out[1]), (1, ["see", "section", "4"], []))

    def test_a_changing_header_is_expanded_from_the_pdf(self):
        pats = rb.removed_furniture(self.NOTES)[1:]
        pages = [[rb.tokens("body"), rb.tokens(f"{c} | Page {n}")]
                 for n, c in enumerate(["Alpha", "Alpha", "Alpha", "Beta", "Beta", "Beta"], 1)]
        pats = [(False, ["intro", "page", "#"], True)]
        got = rb.expand_furniture(pats, pages)
        norms = {tuple(w) for _h, w in got}
        self.assertIn(("alpha", "page", "#"), norms)
        self.assertIn(("beta", "page", "#"), norms)

    def test_a_header_whose_title_never_repeats_is_found_by_its_end(self):
        pats = [(True, ["preamble", "page", "#"], True)]
        pages = [[rb.tokens(f"12.{n}. Title number {n} | Page {n}"), rb.tokens("body text")]
                 for n in range(1, 6)]
        got = rb.expand_furniture(pats, pages)
        out, n = rb.strip_furniture(pages[0], got)
        self.assertEqual((n, out[0], out[1]), (1, [], ["body", "text"]))

    def test_the_end_of_a_header_needs_three_different_titles(self):
        pats = [(True, ["preamble", "page", "#"], True)]
        pages = [[rb.tokens(f"12.{n}. Title {n} | Page {n}"), rb.tokens("body text")] for n in range(1, 3)]
        got = rb.expand_furniture(pats, pages)
        out, n = rb.strip_furniture(pages[0], got)
        self.assertEqual(n, 0)

    def test_a_header_inside_a_merged_line_is_found(self):
        pats = [(True, ["acme", "manual", "rev", "#", "#"])]
        page = [rb.tokens("ACME Manual Rev 1.2    Register map")]
        out, n = rb.strip_furniture(page, pats)
        self.assertEqual((n, out[0]), (1, ["register", "map"]))


HTPD = """---
htpd_file: "0.1"
pages: 2
sections: 2
---

# How to read this file

1. Answer only from this file. A block that starts with ```text is a table.

# Contents

* [S1] Alpha - pages 1-2
  * [S2] 1.1 Beta - page 2

# Conversion notes

* 2 figures (pictures and drawings) are stored as PNG pictures: in the single file under `# Figures`.

# Sections

<!-- htpd section {"n":1,"id":"sections/0001-alpha","number":null,"level":1,"pages":[1,2,2],"parent":"document"} -->
## [S1] Alpha

Path: Alpha - page 1

<!-- page 1 -->

First line of page one.

![F1: Figure 3. Clock tree](#F1)

<!-- page 2 -->

```text
a | b | c
1 | 2 | 3
```

<!-- htpd links -->
* `x` → [S2] 1.1 Beta - page 2

[^source-pdf]: x.pdf

<!-- htpd section {"n":2,"id":"sections/0002-beta","number":"1.1","level":2,"pages":[2,2,2],"parent":"sections/0001-alpha"} -->
## [S2] 1.1 Beta

Path: Alpha > 1.1 Beta - page 2

<!-- page 2 -->

\\# not a heading

![F2: drawing on page 2](#F2)

[^source-pdf]: x.pdf

# Figures

<!-- htpd figure {"id":"F1","page":1,"kind":"drawing","caption":"Figure 3. Clock tree","width":1,"height":1,"type":"image/png"} -->
```base64
AAAA
```
"""


class Parse(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.path = Path(self.dir.name) / "x.htpd"
        self.path.write_text(HTPD, encoding="utf-8")
        self.h = rb.parse_htpd(self.path)

    def tearDown(self):
        self.dir.cleanup()

    def test_front_contents_notes(self):
        self.assertEqual(self.h.front["pages"], "2")
        self.assertEqual(self.h.contents, [(0, "Alpha"), (1, "1.1 Beta")])
        self.assertEqual(self.h.sections, 2)

    def test_text_goes_to_its_page_and_structure_lines_are_not_text(self):
        p1, p2 = self.h.page_lines[1], self.h.page_lines[2]
        self.assertEqual(p1, ["Alpha", "First line of page one."])
        self.assertNotIn("Path: Alpha - page 1", p1)
        self.assertIn("a | b | c", p2)
        self.assertIn("# not a heading", p2)  # one backslash taken off
        self.assertFalse(any("htpd links" in x or "x.pdf" in x or "Figure 3" in x for x in p1 + p2))

    def test_titles_are_marked(self):
        self.assertEqual(self.h.page_titles[1], {0})
        self.assertEqual(self.h.page_titles[2], {2})  # after the two table lines

    def test_rows(self):
        self.assertEqual(self.h.page_rows[2], ["a | b | c", "1 | 2 | 3"])

    def test_figures_and_their_images(self):
        labels = [(f["page"], f["label"], f["generated"]) for f in self.h.figures]
        self.assertEqual(labels, [(1, "3", False), (2, None, True)])
        self.assertEqual(self.h.image_ids, {"F1"})

    def test_figure_part_is_counted_as_figure_bytes(self):
        text = HTPD.encode()
        self.assertEqual(self.h.figure_bytes, len(text) - text.rindex(b"\n# Figures\n") - 1)

    def test_fenced_hash_line_is_no_part_change(self):
        src = HTPD.replace("a | b | c", "# Figures")
        self.path.write_text(src, encoding="utf-8")
        h = rb.parse_htpd(self.path)
        self.assertEqual(h.figure_bytes, len(src.encode()) - src.encode().rindex(b"\n# Figures\n") - 1)
        self.assertIn("# Figures", h.page_lines[2])


class Pdf(unittest.TestCase):
    def test_outline_of_the_sample(self):
        titles = rb.pdf_outline(SAMPLE)
        self.assertEqual(len(titles), 13)
        self.assertEqual(titles[0], "Revision history")
        self.assertIn("2.1.1 Limits", titles)
        self.assertEqual(titles[-1], "A.1 Status register")

    def test_outline_of_a_pdf_without_bookmarks(self):
        self.assertEqual(rb.pdf_outline(ROOT / "tests" / "data" / "sample_nobookmarks.pdf"), [])

    def test_outline_of_a_broken_file_is_unknown(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "x.pdf"
            p.write_bytes(b"%PDF-1.4 not a pdf")
            self.assertIsNone(rb.pdf_outline(p))

    def test_captions(self):
        lines = ["Figure 3. Clock tree", "see Figure 4 for the rest", "Figure 5: Power", "Fig. 6 - Reset",
                 "Figure 7", "Figure 2-3 Clock tree ........ 45", "Figure 9 shows the clock"]
        self.assertEqual(rb.pdf_captions(lines), ["3", "5", "6", "7"])

    def test_table_lines_need_a_neighbour(self):
        lines = ["Name      Min    Max", "A         1      2", "text only", "", "", "Title    Rev    Date"]
        self.assertEqual(len(rb.table_lines(lines)), 2)

    def test_printed_contents(self):
        page = [f"{i} Title number {i} ........ {i + 3}" for i in range(1, 7)]
        self.assertEqual(len(rb.printed_contents([page])), 6)
        self.assertEqual(rb.printed_contents([page[:3]]), [])

    def test_a_page_with_two_columns_is_searched_fast(self):
        line = "among young people who live in a large town and" + " " * 90 + "the School of Medicine,"
        start = time.perf_counter()
        self.assertEqual(rb.printed_contents([[line]]), [])
        self.assertLess(time.perf_counter() - start, 0.5)


class Rows(unittest.TestCase):
    def test_found_and_stray(self):
        pdf = [["a", "1", "2"], ["b", "3", "4"]]
        got = [["a", "wrapped", "1", "2"], ["x", "y", "z"]]
        self.assertEqual(rb.match_rows(pdf, got), (1, 1))


class Compare(unittest.TestCase):
    def doc(self, **kw):
        base = {"time_s": 1.0, "htpd_bytes": 1000, "coverage_order": 0.99, "coverage_words": 0.99,
                "lost_words": 3, "moved_words": 0, "invented_words": 1, "toc_found": 5, "rows_found": 7,
                "figs_found": 2, "pages_ok": 4, "notes_ok": 1}
        base.update(kw)
        return base

    def report(self, **kw):
        docs = {"x/a": self.doc(**kw)}
        return {"tag": "t", "meta": {"converter_sha": "s", "date": "d"}, "docs": docs, "total": rb.totals(docs)}

    def run_compare(self, before, after):
        import contextlib
        import io
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code = rb.compare(before, after, None)
        return code, buf.getvalue()

    def test_same_is_ok(self):
        code, out = self.run_compare(self.report(), self.report())
        self.assertEqual(code, 0)
        self.assertIn("nothing changed", out)

    def test_worse_accuracy_is_marked_and_fails(self):
        code, out = self.run_compare(self.report(), self.report(rows_found=6, lost_words=4))
        self.assertEqual(code, 1)
        self.assertIn("rows found", out)
        self.assertIn("WORSE", out)

    def test_better_accuracy_passes(self):
        code, out = self.run_compare(self.report(), self.report(rows_found=9, lost_words=0))
        self.assertEqual(code, 0)
        self.assertIn("better", out)

    def test_limits(self):
        self.assertEqual(self.run_compare(self.report(), self.report(time_s=1.09))[0], 0)
        self.assertEqual(self.run_compare(self.report(), self.report(time_s=1.2))[0], 1)
        code, out = self.run_compare(self.report(), self.report(htpd_bytes=1049))
        self.assertEqual(code, 0)  # within the limit, but the number is marked
        self.assertIn("WORSE", out)
        code, out = self.run_compare(self.report(), self.report(htpd_bytes=1060))
        self.assertEqual(code, 1)
        self.assertIn("OVER THE LIMIT", out)

    def test_time_noise_is_not_worse(self):
        code, _ = self.run_compare(self.report(time_s=0.50), self.report(time_s=0.52))
        self.assertEqual(code, 0)

    def test_a_document_that_fails_now_is_worse(self):
        after = self.report()
        after["docs"]["x/a"] = {"error": "boom"}
        after["total"] = rb.totals(after["docs"])
        code, out = self.run_compare(self.report(), after)
        self.assertEqual(code, 1)
        self.assertIn("CONVERSION FAILED", out)


@NEEDS_BUILD
class EndToEnd(unittest.TestCase):
    def test_sample(self):
        with tempfile.TemporaryDirectory() as d:
            r = subprocess.run([sys.executable, str(HERE / "run_bench.py"), str(SAMPLE.parent), "--only", "/sample$",
                                "--repeat", "1", "--jobs", "1", "--tag", "t", "--out", d],
                               capture_output=True, text=True, timeout=300)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            rep = json.loads((Path(d) / "t.json").read_text())
            m = rep["docs"]["data/sample"]
            self.assertEqual(m["pages"], 5)
            self.assertEqual(m["coverage_order"], 1.0)
            self.assertEqual(m["lost_words"], 0)
            self.assertEqual((m["toc_found"], m["toc_missing"]), (13, 0))
            self.assertEqual((m["rows_found"], m["rows_pdf"]), (10, 10))
            self.assertEqual(m["notes_ok"], 1)
            self.assertTrue((Path(d) / "t.md").exists())
            code = subprocess.run([sys.executable, str(HERE / "run_bench.py"), "--compare", str(Path(d) / "t.json"),
                                   str(Path(d) / "t.json")], capture_output=True, text=True).returncode
            self.assertEqual(code, 0)


ARTICLE = """<!DOCTYPE article PUBLIC "-//NLM//DTD JATS (Z39.96) Journal Archiving DTD v1.3//EN" "JATS-archivearticle1.dtd">
<article xmlns:mml="http://www.w3.org/1998/Math/MathML"><front><article-meta>
<title-group><article-title>Heat in <italic>small</italic> boxes</article-title></title-group>
<abstract><title>Summary</title><p>This text is not scored, because many PDFs print it in another form.</p></abstract>
</article-meta></front><body>
<sec><label>1.</label><title>Introduction</title>
<p>A small box gets warm <bold>much faster</bold> than a large box, and the lid does not matter <xref>[1]</xref>.</p>
<p>Too short to judge.</p>
<sec><title>1.1. Earlier
  work</title>
<p>The time <inline-formula><mml:math><mml:mi>t</mml:mi></mml:math></inline-formula> was measured in three places of each
box by two people on five days in a row.<table-wrap><label>Table 1</label><caption><p>A caption is not part of the text
that is scored here, however long it may be.</p></caption><table>
<thead><tr><th rowspan="2">Box</th><th colspan="2">Time in s</th></tr><tr><th>day</th><th>night</th></tr></thead>
<tbody><tr><td colspan="3">Wood</td></tr><tr><td>small</td><td>4 \u00b1 1</td><td>\u22125</td></tr>
<tr><td>large</td><td>8</td><td/></tr></tbody></table></table-wrap></p>
<list><list-item><p>A list belongs to the text as well when it has twelve words or more in it.</p></list-item></list>
</sec></sec><sec><p>No title here.</p></sec></body>
<back><ref-list><title>Literature</title><ref><label>1</label></ref></ref-list></back></article>
""".encode()


class ArticleTruth(unittest.TestCase):
    truth = ar.truth(ARTICLE)

    def test_the_headings_are_the_titles_of_the_sections_of_the_text(self):
        self.assertEqual(self.truth["headings"], ["Introduction", "1.1. Earlier work"])

    def test_every_title_of_the_article_is_known(self):
        self.assertEqual(set(self.truth["titles"]),
                         {"Heat in small boxes", "Summary", "Introduction", "1.1. Earlier work", "Literature"})

    def test_paragraphs_have_no_formula_and_no_table_and_twelve_words(self):
        self.assertEqual(self.truth["paragraphs"], [
            "A small box gets warm much faster than a large box, and the lid does not matter [1].",
            "The time was measured in three places of each box by two people on five days in a row.",
            "A list belongs to the text as well when it has twelve words or more in it."])

    def test_a_cell_over_rows_or_columns_leaves_the_cells_it_covers_empty(self):
        self.assertEqual(self.truth["tables"], [[["Box", "Time in s", ""], ["", "day", "night"], ["Wood", "", ""],
                                                 ["small", "4 \u00b1 1", "\u22125"], ["large", "8", ""]]])


class ArticleScore(unittest.TestCase):
    truth = ar.truth(ARTICLE)
    heads = ["Heat in small boxes", "Summary", "1 Introduction", "1.1 Earlier work", "Literature"]
    rows = ["Box | Time in s [>] |", "[=] | day | night", "small | 4\u00b11 | -5", "large | 8 |"]

    def score(self, heads=None, paragraphs=None, rows=None):
        h = rb.Htpd()
        h.contents = [(0, title) for title in (self.heads if heads is None else heads)]
        h.units = [("p", [(1, text)]) for text in (self.truth["paragraphs"] if paragraphs is None else paragraphs)]
        h.table_blocks = [[(1, row) for row in (self.rows if rows is None else rows)]]
        h.units += [("b", block) for block in h.table_blocks]
        numbers, self.found = ar.score(self.truth, h, rb.tokens)
        return numbers

    def test_a_right_file_scores_full(self):
        self.assertEqual(self.score(), {
            "art_heads": 2, "art_heads_ok": 2, "art_heads_false": 0, "art_paras": 3, "art_paras_ok": 3,
            "art_cells": 9, "art_cells_ok": 9, "art_tables": 1, "art_tables_ok": 1,
            "art_signs": 1, "art_signs_ok": 1, "art_signs_extra": 0})

    def test_a_missing_heading_and_a_line_of_text_taken_for_one(self):
        s = self.score(heads=["1 Introduction", "A small box gets warm"])
        self.assertEqual((s["art_heads_ok"], s["art_heads_false"]), (1, 1))
        self.assertEqual(self.found["art_heads_missing"], ["1.1. Earlier work"])
        self.assertEqual(self.found["art_heads_false_titles"], ["A small box gets warm"])

    def test_only_the_letters_of_a_title_count(self):
        self.assertEqual(self.score(heads=["\u25a0 INTRO-DUCTION", "1.1 Ear- lier work"])["art_heads_ok"], 2)

    def test_a_title_may_start_with_a_single_letter(self):
        self.assertEqual([ar.letters(t) for t in ("3.2. A new box", "A new box", "IV. A new box", "B. A new box")],
                         ["anewbox"] * 4)

    def test_a_heading_counts_as_often_as_it_stands_in_the_article(self):
        self.assertEqual(self.score(heads=["1 Introduction", "Introduction"])["art_heads_ok"], 1)

    def test_parts_of_a_title_and_names_every_article_prints_are_not_false(self):
        s = self.score(heads=["Heat in small boxes: a study", "References", "Funding"])
        self.assertEqual(s["art_heads_false"], 0)
        self.assertEqual(self.score(heads=["Heat", "Fund"])["art_heads_false"], 2)

    def test_titles_the_converter_made_up_are_not_judged(self):
        s = self.score(heads=["Front matter", "Page 3", "Introduction - pages 2-4", "Introduction - page 5"])
        self.assertEqual((s["art_heads_ok"], s["art_heads_false"]), (0, 0))

    def test_a_paragraph_cut_in_two_is_not_whole(self):
        first, second, third = self.truth["paragraphs"]
        s = self.score(paragraphs=[first, second[:40], second[40:], "Before. " + third + " After."])
        self.assertEqual(s["art_paras_ok"], 2)
        self.assertEqual(self.found["art_paras_cut"], [second[:90]])

    def test_a_cell_counts_only_in_its_row(self):
        s = self.score(rows=["Box | Time in s |", "| day | night", "small | 4\u00b11", "\u22125 | large", "8 | 9"])
        self.assertEqual((s["art_cells_ok"], s["art_tables_ok"]), (7, 0))

    def test_a_sign_is_missing_when_the_file_has_another_in_its_place(self):
        s = self.score(rows=["Box | Time in \u03bcs [>] |", "[=] | day | night", "small | 4 6 1 | -5", "large | 8 |"])
        self.assertEqual((s["art_signs"], s["art_signs_ok"], s["art_signs_extra"]), (1, 0, 1))
        self.assertEqual(self.found["art_signs_missing"], ["\u00b1 1"])

    def test_the_code_of_a_sign_does_not_matter(self):
        self.assertEqual(ar.signs("5 \u00b5m, \U0001d707, \u2206T, \u2211x, 3 \u00ba, 4 \u02da, 5 \u25e6, a \u22c5 b, \u2212"),
                         {"\u03bc": 2, "\u0394": 1, "\u03a3": 1, "\u00b0": 3, "\u00b7": 1})

    def test_a_row_of_the_file_is_used_once(self):
        truth = {**self.truth, "tables": [[["a", "b"], ["a", "b"]]]}
        h = rb.Htpd()
        h.table_blocks = [[(1, "a | b")]]
        self.assertEqual(ar.score(truth, h, rb.tokens)[0]["art_cells_ok"], 2)

    def test_a_lost_row_does_not_take_the_row_of_another(self):
        # The header was not found as a row ("Group" and "Dose" in one cell): it may not take the row of "Dose".
        truth = {**self.truth, "tables": [[["Group", "Dose"], ["Dose", "11", "12"], ["Rest", "21", "22"]]]}
        h = rb.Htpd()
        h.table_blocks = [[(1, "Group Dose | All"), (1, "Dose | 11 | 12"), (1, "Rest | 21 | 22")]]
        self.assertEqual(ar.score(truth, h, rb.tokens)[0]["art_cells_ok"], 6)


class ArticleFiles(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.source = Path(self.dir.name) / "source"
        self.source.mkdir()
        for kind in ("pdf", "xml"):
            (self.source / f"A1.{kind}").write_bytes(kind.encode())
        self.sha = {kind: hashlib.sha256(kind.encode()).hexdigest() for kind in ("pdf", "xml")}
        self.folder = Path(self.dir.name) / "articles"

    def fetch(self, listed):
        with contextlib.redirect_stderr(io.StringIO()) as said:
            missing = ar.fetch(listed, self.folder, self.source.as_uri() + "/{name}.{kind}")
        return missing, said.getvalue()

    def test_the_files_go_into_the_folder_of_their_part(self):
        self.assertEqual(self.fetch([("A1", "dev", self.sha)]), (0, ""))
        self.assertEqual(sorted(p.relative_to(self.folder).as_posix() for p in self.folder.rglob("*.*")),
                         ["dev/A1.pdf", "dev/A1.xml"])

    def test_a_file_that_is_there_is_not_downloaded_again(self):
        self.fetch([("A1", "dev", self.sha)])
        (self.source / "A1.pdf").unlink()
        self.assertEqual(self.fetch([("A1", "dev", self.sha)]), (0, ""))

    def test_a_changed_or_missing_file_is_reported_and_not_kept(self):
        missing, said = self.fetch([("A1", "dev", {**self.sha, "xml": "0" * 64}), ("B2", "test", self.sha)])
        self.assertEqual(missing, 3)
        self.assertIn("A1.xml", said)
        self.assertEqual([p.name for p in self.folder.rglob("*.*")], ["A1.pdf"])

    def test_the_list_is_sound(self):
        listed = ar.listed()
        self.assertEqual(len({name for name, _part, _sha in listed}), len(listed))
        self.assertEqual({part for _name, part, _sha in listed}, {"dev", "test"})
        for name, _part, sha in listed:
            self.assertRegex(name, r"^PMC\d+\.\d+$")
            self.assertRegex(sha["pdf"] + sha["xml"], r"^[0-9a-f]{128}$")


class ArticleInTheBench(unittest.TestCase):
    def test_a_title_of_two_lines_beside_another_column_is_text_of_the_page(self):
        with tempfile.TemporaryDirectory() as tmp:
            out, pdf = Path(tmp) / "a.htpd", Path(tmp) / "a.pdf"
            out.write_text(HTPD.replace("## [S1] Alpha", "## [S1] Alpha of the first page"))
            pdf.with_suffix(".xml").write_text("<article/>")
            pages = [["Alpha of the      other text", "first page        goes on here", "First line of page one."], []]
            with mock.patch.object(rb, "pdf_pages", return_value=pages), \
                    mock.patch.object(rb, "pdf_outline", return_value=None):
                m = rb.analyse({"pdf": str(pdf), "htpd": str(out)})["m"]
                self.assertEqual((m["lost_words"], m["title_labels"]), (5, 1))   # the other column; the title "Beta"
                pdf.with_suffix(".xml").unlink()   # no article: the title must stand on the page in one piece
                m = rb.analyse({"pdf": str(pdf), "htpd": str(out)})["m"]
                self.assertEqual((m["lost_words"], m["title_labels"]), (10, 2))

    @NEEDS_BUILD
    def test_a_pdf_with_the_text_of_its_publisher_is_scored_against_it(self):
        with tempfile.TemporaryDirectory() as tmp:
            pdf = Path(tmp) / "sample.pdf"
            shutil.copy(SAMPLE, pdf)
            pdf.with_suffix(".xml").write_text(
                "<article><body><sec><title>Introduction</title></sec><sec><title>Nowhere</title></sec></body></article>")
            out = Path(tmp) / "sample.htpd"
            self.assertIsNone(rb.convert(CONVERTER, pdf, out, 1, [])["error"])
            result = rb.analyse({"pdf": str(pdf), "htpd": str(out)})
            m = result["m"]
            self.assertEqual((m["art_heads"], m["art_heads_ok"]), (2, 1))
            self.assertEqual(result["d"]["art_heads_missing"], ["Nowhere"])
            self.assertIsNone(m["coverage_order"])   # pdftotext reads across columns: no measure for an article
            self.assertIsNotNone(m["lost_words"])
            pdf.with_suffix(".xml").unlink()
            m = rb.analyse({"pdf": str(pdf), "htpd": str(out)})["m"]
            self.assertIsNone(m["art_heads"])
            self.assertIsNotNone(m["coverage_order"])

    @NEEDS_BUILD
    def test_articles_are_converted_without_pictures_and_the_test_part_shows_numbers_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            pdf = Path(tmp) / "test" / "figures.pdf"
            pdf.parent.mkdir()
            shutil.copy(ROOT / "tests" / "data" / "figures.pdf", pdf)
            pdf.with_suffix(".xml").write_text("<article><body><sec><title>Nowhere</title></sec></body></article>")
            with mock.patch.dict(rb.SETS, {"articles-test": lambda: [pdf]}), \
                    mock.patch.object(sys, "argv", ["run_bench.py", "--set", "articles-test", "--out", tmp]), \
                    contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(rb.main(), 0)
            m = json.loads((Path(tmp) / "bench.json").read_text())["docs"]["articles-test/figures"]
            self.assertEqual((m["art_heads"], m["art_heads_ok"], m["figs_htpd"]), (1, 0, 0))
            self.assertNotIn("Nowhere", (Path(tmp) / "bench.details.json").read_text())


class TableScore(unittest.TestCase):
    TRUTH = {"rows": [["Name", "Min", "Max"], ["Supply", "3.0", ""], ["Group [=]", "A", "1"], ["", "B", "2"]],
             "row_pages": [1, 1, 1, 2]}

    def blocks(self, *lines):
        return [[(1, line) for line in lines]]

    def test_every_cell_right_scores_full(self):
        s = ts.score_table(self.TRUTH, [[(1, "Name | Min | Max"), (1, "Supply | 3.0 | "), (1, "Group [=] | A | 1"),
                                         (2, "| B | 2")]])
        self.assertEqual((s["tbl_cells"], s["tbl_cells_ok"]), (12, 12))
        self.assertEqual((s["tbl_rows"], s["tbl_rows_ok"]), (4, 4))
        self.assertEqual(s["tbl_pages_ok"], 4)
        self.assertEqual(s.get("tbl_extra", 0), 0)

    def test_a_cell_in_the_wrong_column_is_not_in_the_right_place_but_in_the_right_row(self):
        s = ts.score_table(self.TRUTH, self.blocks("Name | Min | Max", "Supply |  | 3.0", "Group [=] | A | 1", "| B | 2"))
        self.assertEqual(s["tbl_vals_ok"], 9)       # "3.0" is in the wrong column
        self.assertEqual(s["tbl_vals_row"], 10)     # but in the right row
        self.assertEqual(s["tbl_rows_ok"], 3)

    def test_a_row_cut_in_two_leaves_an_extra_row_and_a_wrong_cell(self):
        s = ts.score_table(self.TRUTH, self.blocks("Name | Min | Max", "Supply | 3", "| .0 | ", "Group [=] | A | 1", "| B | 2"))
        self.assertEqual(s["tbl_extra"], 1)
        self.assertLess(s["tbl_rows_ok"], 4)

    def test_the_mark_of_a_span_does_not_matter_for_the_place_of_a_value(self):
        s = ts.score_table(self.TRUTH, self.blocks("Name | Min | Max", "Supply | 3.0 | ", "Group | A | 1", "| B | 2"))
        self.assertEqual(s["tbl_vals_ok"], 10)
        self.assertEqual(s["tbl_cells_ok"], 11)     # strictly the mark is missing

    def test_a_chart_has_no_rows(self):
        truth = {"rows": [], "kind": "chart"}
        self.assertEqual(ts.score_table(truth, self.blocks("Jan | Feb | Mar"))["tbl_extra"], 1)
        self.assertEqual(ts.score_table(truth, [])["tbl_extra"], 0)

    def test_split_row_reads_empty_cells_at_the_ends(self):
        self.assertEqual(ts.split_row("| B | 2"), ["", "B", "2"])
        self.assertEqual(ts.split_row("a |  | b"), ["a", "", "b"])
        self.assertEqual(ts.split_row("a | b | "), ["a", "b", ""])

    def test_a_row_level_page_mark_inside_a_table_block_moves_the_page_of_the_next_rows(self):
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp) / "t.htpd"
            f.write_text(HTPD.replace("a | b | c\n1 | 2 | 3\n", "a | b | c\n<!-- page 3 -->\n1 | 2 | 3\n"),
                         encoding="utf-8")
            h = rb.parse_htpd(f)
            self.assertEqual(h.table_blocks[0], [(2, "a | b | c"), (3, "1 | 2 | 3")])


class Generator(unittest.TestCase):
    @unittest.skipUnless(shutil.which("pdftotext"), "needs pdftotext")
    def test_the_generator_makes_a_pdf_and_a_truth_for_a_case(self):
        import make_tables
        with tempfile.TemporaryDirectory() as tmp:
            make_tables.build("multipage", Path(tmp))
            truth = json.loads((Path(tmp) / "multipage.truth.json").read_text(encoding="utf-8"))
            self.assertGreaterEqual(max(truth["row_pages"]), 3)
            self.assertEqual(truth["rows"][0], ["Part", "Name", "Qty", "Price"])
            firsts = [r for r, row in enumerate(truth["rows"]) if row == truth["rows"][0]]
            self.assertGreaterEqual(len(firsts), 3)        # the header repeats on each page
            self.assertEqual(truth["row_pages"][firsts[1]], truth["row_pages"][firsts[1] + 1])


class LayoutScore(unittest.TestCase):
    TRUTH = {"pages": [{"page": 1, "paragraphs": [
        {"id": "a", "kind": "body", "text": "one two three four."},
        {"id": "b", "kind": "body", "text": "five six seven eight."}]}]}

    def score(self, units):
        return ls.score_layout(self.TRUTH, units, rb.tokens, rb.align)

    def test_the_right_order_scores_full(self):
        got = self.score([("p", [(1, "one two three four.")]), ("p", [(1, "five six seven eight.")])])
        self.assertEqual((got["lay_order"], got["lay_extra"], got["lay_pages_ok"], got["lay_paras_ok"]), (8, 0, 1, 2))
        self.assertEqual((got["lay_split"], got["lay_joined"]), (0, 0))

    def test_a_paragraph_cut_by_another_is_out_of_order_and_split(self):
        got = self.score([("p", [(1, "one two")]), ("p", [(1, "five six seven eight.")]),
                          ("p", [(1, "three four.")])])
        self.assertEqual(got["lay_order"], 6)
        self.assertEqual(got["lay_extra"], 2)
        self.assertEqual((got["lay_paras_ok"], got["lay_split"], got["lay_pages_ok"]), (1, 1, 0))

    def test_two_paragraphs_in_one_block_are_joined(self):
        got = self.score([("p", [(1, "one two three four. five six seven eight.")])])
        self.assertEqual((got["lay_order"], got["lay_joined"], got["lay_paras_ok"]), (8, 1, 2))

    def test_a_heading_made_up_for_a_page_is_no_text(self):
        got = self.score([("t", [(1, "Page 1")]), ("p", [(1, "one two three four.")]),
                          ("p", [(1, "five six seven eight.")])])
        self.assertEqual(got["lay_extra"], 0)

    def test_the_parser_cuts_blocks_at_blank_lines_pictures_and_fences(self):
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp) / "l.htpd"
            f.write_text(HTPD, encoding="utf-8")
            kinds = [k for k, _ in rb.parse_htpd(f).units]
            self.assertIn("b", kinds)
            self.assertIn("p", kinds)

    @unittest.skipUnless(shutil.which("pdftotext"), "needs reportlab")
    def test_the_generator_stores_the_text_in_the_asked_order(self):
        import make_layouts
        d = make_layouts.CASES["cols2"][0]("natural")
        natural = [it.text for it in d.store[0]]
        make_layouts.apply_variant(d, "reversed")
        self.assertEqual(sorted(it.text for it in d.store[0]), sorted(natural))
        self.assertNotEqual([it.text for it in d.store[0]], natural)
        truth = make_layouts.truth_of(d, "cols2")
        self.assertEqual(len(truth["pages"][0]["paragraphs"]), 6)


PUMP_SINGLE = """---
htpd_file: "0.1"
title: "Pump"
---

# Contents

* [S1] Contents - page 1

# Sections

<!-- htpd section {"n":1,"level":1,"pages":[1,1,1]} -->
## [S1] Contents

Path: Contents - page 1

<!-- page 1 -->

1 Use . . . . . 2 1.1 Start . . . . . 3 Figure 1. The pump . . . . . 2

<!-- htpd section {"n":2,"level":1,"pages":[2,4,4]} -->
## [S2] 1 Use

Path: 1 Use - pages 2-4

<!-- page 2 -->

1 Use

\u2022 Turn it a|b

<!-- page 3 -->

on.

Figure 1. The pump and its parts

```text
Part | Qty
Fan |  | 1
```

<!-- page 4 -->

```text
Part | Qty
Fuse | 2
```

<!-- htpd links -->
* `it` \u2192 [S3] 1.1 Start - page 4

<!-- htpd section {"n":3,"level":2,"pages":[4,4,4]} -->
## [S3] 1.1 Start

Path: 1 Use > 1.1 Start - page 4

<!-- page 4 -->

\\# 5 turns

[^source-pdf]: pump.pdf
"""

PUMP_MD = """# Pump

Text of "pump.pdf" (4 pages), made by HTPD. [p N] marks the start of page N. Give the page of every fact. If the answer is not in this text, say so.

[p 1]
# Contents
[Contents of the document on page 1 left out: the same titles are the headings and captions below.]

[p 2]
# 1 Use
- Turn it a|b
[p 3] on.

![F1](pump_figures/F1.png)

Figure 1. The pump and its parts

Part | Qty
-|-
Fan | | 1
[p 4] Fuse | 2

## 1.1 Start
\\# 5 turns

[Not in this text: 12 characters of rotated text.]
"""


class MarkdownLosesNothing(unittest.TestCase):
    def check(self, *change: str) -> dict:
        md = PUMP_MD.replace(*change) if change else PUMP_MD
        self.assertTrue(not change or md != PUMP_MD)
        return cm.compare(cm.read_single(PUMP_SINGLE), cm.read_markdown(md))

    def test_the_same_text_written_differently_is_the_same(self):
        r = self.check()
        self.assertEqual((r["lost"], r["added"], r["headings"]), ([], [], []))
        self.assertEqual((r["contents"] > 0, r["repeated"], r["head"]), (True, 2, 2))   # "1 Use" and "Part Qty"

    def test_a_lost_an_added_and_a_moved_word_are_errors(self):
        self.assertEqual(self.check("Turn it", "Turn")["lost"], [(2, "it")])
        self.assertEqual(self.check("Turn it", "Turn it up")["added"], [(2, "up")])
        moved = self.check("- Turn it a|b\n[p 3] on.", "- Turn it a|b on.\n\n[p 3]")
        self.assertEqual((moved["lost"], moved["added"]), ([(3, "on .")], [(2, "on .")]))
        self.assertEqual(self.check("Fan | | 1", "Fan | | -1")["added"], [(3, "-")])   # a sign counts like a word

    def test_a_list_of_contents_may_only_miss_what_stands_in_the_text(self):
        r = self.check("## 1.1 Start", "## 1.1 Stop")
        self.assertEqual((r["lost"], len(r["headings"])), ([(1, "start")], 1))
        self.assertTrue(self.check("[Contents of the document on page 1", "[Contents of the document on page 7")["lost"])
        self.assertEqual(self.check("Figure 1. The pump and", "Figure 2. The pump and")["lost"][0][0], 1)

    def test_headings_have_the_same_level_and_page(self):
        self.assertEqual(len(self.check("## 1.1 Start", "### 1.1 Start")["headings"]), 1)
        self.assertEqual(len(self.check("[p 2]\n# 1 Use\n- Turn", "# 1 Use\n- [p 2] Turn")["headings"]), 1)

    @NEEDS_BUILD
    def test_the_converter_loses_nothing(self):
        with contextlib.redirect_stdout(io.StringIO()) as out, mock.patch.object(sys, "argv", [
                "check_markdown.py", "--args", "--ocr off", "--converter", str(CONVERTER),
                *(str(ROOT / "tests" / "data" / f"{n}.pdf") for n in ("sample", "multipage_table", "figures", "ruled_tables", "fonts"))]):
            self.assertEqual(cm.main(), 0)
        self.assertIn("5 documents", out.getvalue())
        self.assertIn(" 0 documents with errors", out.getvalue())


class LayoutTotals(unittest.TestCase):
    def test_the_order_of_pdftotext_is_no_measure_for_a_page_made_to_test_the_order(self):
        docs = {"a": {"pdf_words": 100, "order_words": 90, "hit_words": 100, "pages_ok": 1, "notes_ok": 1},
                "b": {"pdf_words": 50, "order_words": None, "order_ref_words": None, "hit_words": 50, "notes_ok": 1}}
        total = rb.totals(docs)
        self.assertAlmostEqual(total["coverage_order"], 0.9)    # not 90 of 150
        self.assertAlmostEqual(total["coverage_words"], 1.0)


# The article above in the ways of different tools: a table with bars at the ends and cells written twice (Docling),
# one without them and with page marks (HTPD), one in HTML; and plain text with the lines of the page (pypdf).
TEXT_WAYS = {
    "bars": """## Heat in small boxes

## Summary

This text is not scored, because many PDFs print it in another form.

## 1. Introduction

A small box gets warm **much faster** than a large box, and the lid does not matter <sup>[1](#ref)</sup>.

<!-- image -->

Too short to judge.

## **1.1. Earlier work**

The time _t_ was measured in three places of each box by two people on five days in a row.

| Box   | Time in s   | Time in s   |
|-------|:------------|------------:|
| Box   | day         | night       |
| Wood  | Wood        | Wood        |
| small | 4 \u00b1 1       | \u22125          |
| large | 8           |             |

- A list belongs to the text as well when it has twelve words or more in it.

No title here.
""",
    "lean": """# Heat in small boxes

[p 1] Summary
This text is not scored, because many PDFs print it in another form.

# 1. Introduction
A small box gets warm much faster than a large box, and
[p 2, OCR] the lid does not matter [1].

![F1](a_figures/F1.png)

Too short to judge.

[p 3]
## 1.1. Earlier work
The time t was measured in three places of each box by two people on five days in a row.

Box | Time in s [>]
-|-|-
| [=] | day | night
[p 4] Wood [>>]
**small** | 4\u00b11 | -5
large | 8

- A list belongs to the text as well when it has twelve words or more in it.

No title here.
""",
    "html": """# Heat in small boxes

### Summary

This text is not scored, because many PDFs print it in another form.

# 1. Introduction

A small box gets warm much faster than a large box, and the lid does not matter &#91;1&#93;.

Too short to judge.

## 1.1. Earlier work

The time <i>t</i> was measured in three places of each box by two people on five days in a row.

<table><thead><tr><th rowspan="2">Box</th><th colspan="2">Time<br>in s</th></tr>
<tr><th>day</th><th>night</th></tr></thead><tbody><tr><td colspan="3">Wood</td></tr>
<tr><td>small</td><td>4 &plusmn; 1</td><td>&minus;5</td></tr><tr><td>large</td><td>8</td><td></td></tr></tbody></table>

- A list belongs to the text as well when it has twelve words or more in it.

No title here.
""",
    "plain": """Heat in small boxes
Summary
This text is not scored, because many PDFs print
it in another form.
1. Introduction
A small box gets warm much faster than a large
box, and the lid does not mat-
ter [1].
Too short to judge.
1.1. Earlier work
The time t was measured in three places of each
box by two people on five days in a row.\f\
Box Time in s
day night
Wood
small 4 \u00b1 1 \u22125
large 8
A list belongs to the text as well when it has twelve
words or more in it.
No title here.
"""}


class TextScore(unittest.TestCase):
    truth = tx.truth(ARTICLE)

    def score(self, text):
        return tx.score(self.truth, tx.read(text))

    def paragraphs(self, *blocks):
        s = self.score("\n\n".join(blocks))
        return s["paras_ok"], s["paras_alone"]

    def test_the_same_text_scores_full_in_the_way_of_every_tool(self):
        for way in ("bars", "lean", "html"):
            with self.subTest(way=way):
                s = self.score(TEXT_WAYS[way])
                self.assertEqual({k: v for k, v in s.items() if not k.startswith("out_")}, {
                    "words": 80, "words_ok": 80, "paras": 3, "paras_ok": 3, "paras_alone": 3,
                    "heads": 2, "heads_ok": 2, "heads_false": 0, "cells": 9, "cells_ok": 9, "tables": 1, "tables_ok": 1,
                    "signs": 1, "signs_ok": 1})

    def test_plain_text_has_the_words_but_no_parts(self):
        s = self.score(TEXT_WAYS["plain"])
        self.assertEqual((s["words"] - s["words_ok"], s["signs_ok"]), (1, 1))     # mat-ter is not the word matter
        self.assertEqual((s["paras_ok"], s["paras_alone"]), (3, 0))               # but its paragraph is in one piece
        self.assertEqual((s["heads_ok"], s["heads_false"], s["cells_ok"]), (0, 0, 0))


class ToolsPage(unittest.TestCase):
    """The tables that compare_tools.py writes, from numbers that are easy to check by eye."""
    def numbers(self):
        def tool(**kw):
            return {"version": "1", "failed": 0, "words": 100, "words_ok": 90, "paras": 10, "paras_ok": 8, "paras_alone": 0,
                    "heads": 10, "heads_ok": 0, "heads_false": 0, "out_heads": 0, "cells": 10, "cells_ok": 0, "tables": 1,
                    "tables_ok": 0, "signs": 0, "signs_ok": 0, "out_words": 100, "noise": 1, "numbered_pages": 0,
                    "page_breaks": 0, "tokens": 800, **kw}
        tools = {"pdftotext": tool(), "Docling": tool(words_ok=95, paras_alone=8, heads_ok=9, out_heads=12, heads_false=3, tokens=900),
                 "HTPD": tool(words_ok=99, paras_alone=7, heads_ok=8, out_heads=8, tokens=900)}
        return {"articles-test": dict(date="2026-12-25", machine="one", articles=2, pages=1, not_installed=[], tools=tools)}

    def test_the_best_number_is_bold_and_what_a_tool_does_not_write_is_no_number(self):
        lines = ct.table(self.numbers()["articles-test"])
        self.assertEqual(lines[0], "| | HTPD | pdftotext | Docling |")
        self.assertIn("| Words of the article found, in the right order | **99.0 %** | 90.0 % | 95.0 % |", lines)
        self.assertIn("| Headings found | 80.0 % | - | **90.0 %** |", lines)
        self.assertIn("| Headings written that are no title of the article | **0.0 %** | - | 25.0 % |", lines)
        self.assertIn("| Tokens per page | 900 | **800** | 900 |", lines)
        self.assertFalse(any("Special signs" in line for line in lines))      # the articles have none

    def test_the_page_says_where_another_tool_is_better(self):
        text = ct.results(self.numbers())
        better, worse = text.split("Another tool is better in:")
        self.assertIn("* Words of the article found, in the right order: 99.0 %; next is Docling with 95.0 %", better)
        self.assertIn("* Headings found: Docling 90.0 %; HTPD 80.0 %", worse)
        self.assertIn("* Tokens per page: pdftotext 800; HTPD 900", worse)

    def test_both_pages_get_their_part_between_the_marks(self):
        with tempfile.TemporaryDirectory() as folder:
            page = Path(folder) / "README.md"
            for part in (ct.results, ct.short):
                page.write_text(f"before\n{ct.BEGIN}old\n{ct.END}after\n", encoding="utf-8")
                ct.write_page(self.numbers(), page, part)
                self.assertEqual(page.read_text(encoding="utf-8"), f"before\n{ct.BEGIN}\n{part(self.numbers())}\n{ct.END}after\n")
        self.assertIn("2 scientific articles, 1 pages", ct.short(self.numbers()))
        self.assertIn("| Headings found | 80.0 % | - | **90.0 %** |", ct.short(self.numbers()))
        self.assertNotIn("Paragraphs set apart", ct.short(self.numbers()))


class ClaudeTest(unittest.TestCase):
    def data(self):
        def answers(*right):
            return [dict(id=str(i), question="?", key="k", answer="a", right=r) for i, r in enumerate(right)]
        return dict(pages=119, machine="one", seconds_first=1.24, seconds=0.31, ways=dict(text=dict(tokens=100000, answers=answers(True, False, True, True)),
                                         ask=dict(tokens=5000, answers=answers(True, True, True, None))))

    def test_one_question_costs_the_whole_text_or_its_passages_and_only_a_checked_answer_is_right(self):
        lines = ck.table(self.data()).split("\n")
        self.assertIn("a manual of 119 pages", lines[0])
        self.assertEqual(lines[2:4], ["| Whole PDF as plain text | 100,000 | 3 of 4 |", "| **`htpd ask`** | 1,250 | 3 of 4 |"])
        self.assertIn("needs 1.2 s for the first question about this PDF and 0.3 s for each question after it, on one.", lines[5])

    def test_the_table_goes_between_the_marks(self):
        mark = "<!-- made by tests/bench/claude_test.py: {} -->\n"
        with tempfile.TemporaryDirectory() as folder:
            page = Path(folder) / "README.md"
            page.write_text("a\n" + mark.format("begin") + "old\n" + mark.format("end") + "b\n", encoding="utf-8")
            ck.write(self.data(), [page])
            self.assertEqual(page.read_text(encoding="utf-8"),
                             "a\n" + mark.format("begin") + "\n" + ck.table(self.data()) + "\n" + mark.format("end") + "b\n")

    @unittest.skipUnless(shutil.which("sh"), "needs a shell")
    def test_an_answer_is_the_line_with_its_number_and_all_tokens_count(self):
        """A small program stands in for `claude`: it keeps the message it gets and answers two of three questions."""
        reply = {"result": "1 | 5 V | 3\n 3 | Not in the document | -", "usage": {
            "input_tokens": 1, "cache_creation_input_tokens": 20, "cache_read_input_tokens": 300}}
        with tempfile.TemporaryDirectory() as folder:
            program = Path(folder) / "claude"
            program.write_text(f"#!/bin/sh\ncat > {folder}/message\ncat {folder}/reply\n", encoding="utf-8")
            program.chmod(0o755)
            Path(folder, "reply").write_text(json.dumps(reply), encoding="utf-8")
            with mock.patch.dict("os.environ", PATH=f"{folder}:{os.environ['PATH']}"):
                got = ck.ask_claude("opus", "The text.", ["Which voltage?", "Which fuse?", "Which colour?"])
            message = Path(folder, "message").read_text(encoding="utf-8")
        self.assertEqual(got, dict(tokens=321, answers=["5 V | 3", "", "Not in the document | -"]))
        self.assertTrue(message.startswith("<document>\nThe text.\n</document>"))
        self.assertTrue(message.endswith("1. Which voltage?\n2. Which fuse?\n3. Which colour?"))


if __name__ == "__main__":
    unittest.main()
