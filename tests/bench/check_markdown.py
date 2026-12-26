#!/usr/bin/env python3
"""Checks that the Markdown form loses nothing, and counts what it costs.

    python3 tests/bench/check_markdown.py [FILE.pdf ...] [--set data,eval,articles] [--converter build/htpd]

Converts every PDF twice, with `--single` and with `--md`, and compares the two files page by page: every word and
every sign of the section texts of the .htpd file must stand in the .md file, on the same page and in the same
order, and the .md file must hold nothing else. What may be missing (docs/FORMAT.md section 12) is checked, too:

    contents    entries of a printed list of contents, on the pages that the note in the file names - when each
                of them is a heading or a caption of the .md file
    repeated    a paragraph that only repeats the heading right above it, or the title of the document
    head        the first row of a table, printed again where the table goes on on the next page
    dots        the dots between a title and its page number

Everything else is an error, and the exit code is 1. The headings must be the same, with the same level and page
(a bookmark may name an earlier page than the one its text stands on: there the page of the text counts).
With `pdftotext` it also prints the words and signs (htpd_reader.tokens.count_tokens) and the characters of the
.md file as a share of those of the plain text of the PDF.
"""

from __future__ import annotations

import argparse
import difflib
import json
import re
import statistics
import subprocess
import sys
import tempfile
import time
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "reader"))
import run_bench as rb  # noqa: E402
from htpd_reader.tokens import count_tokens  # noqa: E402

WORDS = re.compile(r"\w+|[^\w\s|\\]")   # a bar stands between two cells, a backslash protects a sign: both are ours
BULLET = re.compile(r"^([•◦▪‣●○–—·■-])(?= )")
DOTS = re.compile(r"(?:[._·…․] ?){4,}")
MARK = re.compile(r"\[p (\d+)(, OCR)?\] ?")
SIGN = re.compile(r"^(?: *- |\d{1,3}[.)] )")
FENCE = re.compile(r"^(`{3,})(text)?$")
NOTE = re.compile(r"^\[(?:Contents of the document|List of figures or tables) on pages? (\d+)(?:-(\d+))? left out: ")
END = re.compile(r"^\[(?:Not in this text: |Pages? without text: |Pages marked OCR |\d+ characters? may be wrong).*\]$")
IMAGE = re.compile(r"^!\[F\d+(?:: .*)?\]\(.*\)$")
MADE_UP = re.compile(r"^(?:Front matter|Page \d+)$")
PART = re.compile(r" - pages? \d+(?:-\d+)?(?:: |$)")
CAPTION = re.compile(r"^(?:figure|fig\.?|table) *[A-Z]?\d", re.I)


def words(line: str) -> list[str]:
    return WORDS.findall(BULLET.sub("-", line))


def key(text: str) -> str:
    """Letters and digits only, in lower case."""
    return re.sub(r"[\W_]+", "", text.lower())


class Doc:
    """The text of a file: the words of each page, the headings, and what the file says about itself."""

    def __init__(self) -> None:
        self.title = ""
        self.pages: dict[int, list[str]] = {}
        self.headings: list[tuple[int, int, str]] = []   # level, page, title
        self.lists: list[tuple[int, int]] = []           # pages of the printed lists that were left out
        self.heads: set[str] = set()                     # first rows of the tables
        self.captions: list[str] = []

    def add(self, page: int, text: str) -> None:
        self.pages.setdefault(page, []).extend(words(text))
        if CAPTION.match(text):
            self.captions.append(key(text))


def read_single(text: str) -> Doc:
    doc = Doc()
    m = re.search(r'^title: "(.*)"$', text, re.M)
    doc.title = m.group(1) if m else ""
    parts = re.split(r"^<!-- htpd section (\{.*\}) -->\n", text.split("\n# Sections\n", 1)[1], flags=re.M)
    for meta, body in zip(parts[1::2], parts[2::2]):
        fields = json.loads(meta)
        head = re.match(r"## \[S\d+\] (.*)\n\nPath: .*\n\n", body)
        assert head, meta
        title = head.group(1)
        if not MADE_UP.match(title) and not PART.search(title):
            doc.headings.append((min(fields["level"], 6), fields["pages"][0], title))
        page, fence = fields["pages"][0], None
        for line in body[head.end():].split("\n"):
            if fence:
                m = re.match(r"^<!-- page (\d+) -->$", line) if fence[1] else None
                if line == fence[0]:
                    fence = None
                elif m:
                    page = int(m.group(1))
                else:
                    doc.add(page, line)
                continue
            m = FENCE.match(line)
            if m:
                fence = (m.group(1), m.group(2))
                continue
            m = re.match(r"^<!-- page (\d+) -->$", line)
            if m:
                page = int(m.group(1))
                continue
            if line == "<!-- htpd links -->" or line.startswith("[^source-pdf]: "):
                break
            if line.startswith("<!-- figure F") or line.startswith("![F") or line == "_No text directly under this heading._":
                continue
            doc.add(page, line[1:] if line.startswith("\\") else line)
    return doc


def read_markdown(text: str) -> Doc:
    doc = Doc()
    lines = text.rstrip("\n").split("\n")
    assert lines[0].startswith("# ") and "made by HTPD. [p N] marks the start of page N." in lines[2], "not a Markdown file of HTPD"
    doc.title = lines[0][2:]
    if END.match(lines[-1]):
        lines.pop()
    page, fence, last = 0, None, ""
    for line in lines[3:]:
        if fence:
            if line == fence:
                fence = None
            else:
                doc.add(page, line)
            continue
        m = re.match(r"^(#{1,6}) (.*)$", line)
        if m:
            doc.headings.append((len(m.group(1)), page, m.group(2)))
            continue
        m = re.match(r"^(`{3,})$", line)
        if m:
            fence = m.group(1)
            continue
        if re.fullmatch(r"-(?:\|-)+", line):
            doc.heads.add(" ".join(words(last)))
            continue
        sign = SIGN.match(line)
        sign_text = sign.group(0) if sign else ""
        rest = line[len(sign_text):]
        m = MARK.match(rest)
        if m:
            page = int(m.group(1))
            rest = rest[m.end():]
        m = NOTE.match(rest)
        if m:
            doc.lists.append((int(m.group(1)), int(m.group(2) or m.group(1))))
        elif not IMAGE.match(rest):
            last = sign_text.lstrip() + (rest[1:] if rest.startswith("\\") else rest)
            doc.add(page, last)
    return doc


def titles_only(text: str, titles: set[str]) -> str:
    """What stays of a text of a printed list when the titles that the file has are taken out."""
    tokens = [t for t in re.findall(r"\w+", DOTS.sub(" ", text).lower())]
    rest, i = [], 0
    longest = max((len(t) for t in titles), default=0)
    while i < len(tokens):
        joined, end = "", 0
        for k in range(i, len(tokens)):
            joined += re.sub("_", "", tokens[k])
            if len(joined) > longest:
                break
            if joined in titles:
                end = k + 1
        if end:
            i = end
        else:
            if not re.fullmatch(r"[\divxl]+", tokens[i]):   # a page number, the section number of a title
                rest.append(tokens[i])
            i += 1
    return " ".join(rest)


def compare(single: Doc, md: Doc) -> dict:
    """The words of the single file that the Markdown file lacks, by reason; "lost" and "added" are errors."""
    out: dict = {"words": sum(map(len, single.pages.values())), "contents": 0, "repeated": 0, "head": 0, "dots": 0,
                 "lost": [], "added": [], "headings": []}
    titles = {key(t) for _, _, t in md.headings}
    for t in list(titles):
        m = re.match(r"(?:chapter|appendix|section|part|annex|register)?(?:[a-z]?\d+)?(.*)$", t)
        titles.add(m.group(1))
        titles.add(re.sub(r"^(?:chapter|appendix|section|part|annex)", "", t))
    titles.discard("")
    repeats = {key(t) for _, _, t in md.headings} | {key(md.title), key(single.title)}
    for page in sorted(set(single.pages) | set(md.pages)):
        a, b = single.pages.get(page, []), md.pages.get(page, [])
        if a == b:
            continue
        listed = any(first <= page <= last for first, last in md.lists)
        gone: list[str] = []
        for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes():
            if tag == "equal":
                continue
            missing, new = a[i1:i2], b[j1:j2]
            if new:
                out["added"].append((page, " ".join(new)))
            if not missing:
                continue
            text = " ".join(missing)
            if all(re.fullmatch(r"[._·…․]+", w) for w in missing):
                out["dots"] += len(missing)
            elif listed:
                gone += missing
            elif key(text) in repeats:
                out["repeated"] += len(missing)
            elif text in md.heads:
                out["head"] += len(missing)
            else:
                out["lost"].append((page, text))
        if gone:
            # A caption goes on in the text of the document: its first words are the entry.
            text = " ".join(gone)
            entries = {key(e) for e in re.split(r"(?: [._·…․]){4,} \w+(?= |$)|(?<=\w) \d+(?= (?:FIGURE|TABLE|Figure|Table) |$)", text)}
            known = titles | {e for e in entries if e and any(c.startswith(e) or re.sub(r"^[a-z]+", "", c).startswith(e) for c in md.captions)}
            rest = titles_only(text, known)
            if rest:
                out["lost"].append((page, rest))
            else:
                out["contents"] += len(gone)
    # The headings: the title of the document may stand at the top only.
    want = [(level, page, title) for level, page, title in single.headings]
    if want and key(want[0][2]) == key(md.title) and (not md.headings or md.headings[0] != want[0]):
        want = want[1:]
    if len(want) == len(md.headings):
        # A bookmark that names a page before the text above its heading: a mark cannot go back.
        reached = 0
        for i, (level, page, title) in enumerate(want):
            reached = max(reached, page)
            if md.headings[i] == (level, reached, title) or (page < md.headings[i][1] and md.headings[i][::2] == (level, title)):
                want[i] = md.headings[i]
    if want != md.headings:
        for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(None, want, md.headings, autojunk=False).get_opcodes():
            if tag != "equal":
                out["headings"].append((want[i1:i2], md.headings[j1:j2]))
    return out


def convert(converter: Path, pdf: Path, out: Path, form: str, extra: list[str]) -> tuple[str, float]:
    started = time.perf_counter()
    r = subprocess.run([str(converter), "convert", str(pdf), form, "-o", str(out), "--force", "-q", *extra],
                       capture_output=True, text=True, timeout=3600)
    seconds = time.perf_counter() - started
    if r.returncode != 0:
        raise RuntimeError(r.stderr.strip())
    return out.read_text(encoding="utf-8"), seconds


def plain_text(pdf: Path) -> str | None:
    try:
        r = subprocess.run(["pdftotext", str(pdf), "-"], capture_output=True, timeout=900)
    except (OSError, subprocess.TimeoutExpired):
        return None
    return r.stdout.decode("utf-8", "replace") if r.returncode == 0 else None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="*", type=Path)
    ap.add_argument("--set", default="data,eval,articles", help="sets of run_bench.py, when no file is given")
    ap.add_argument("--converter", type=Path, default=ROOT / "build" / "htpd")
    ap.add_argument("--args", default="", help="extra options for both conversions, for example '--ocr off'")
    ap.add_argument("--show", type=int, default=3, help="how many errors of a document to show (default 3)")
    ap.add_argument("--no-text", action="store_true", help="only numbers: no name and no text of a document (for articles-test)")
    ap.add_argument("--json", type=Path, help="write all numbers to this file")
    args = ap.parse_args()
    docs = [(p.stem, p, []) for p in args.files]
    if not docs:
        docs = [(f"{s}/{p.stem}", p, rb.SET_ARGS.get(s, [])) for s in args.set.split(",") for p in rb.SETS[s]()]
    rows, bad, reasons, refused = [], 0, Counter(), 0
    with tempfile.TemporaryDirectory() as tmp:
        for name, pdf, extra in docs:
            extra = args.args.split() + extra
            try:
                single, t_single = convert(args.converter, pdf, Path(tmp) / "a.htpd", "--single", extra)
            except RuntimeError:
                refused += 1   # damaged or encrypted: neither form is written
                continue
            md, t_md = convert(args.converter, pdf, Path(tmp) / "a.md", "--md", extra)
            r = compare(read_single(single), read_markdown(md))
            for k in ("words", "contents", "repeated", "head", "dots"):
                reasons[k] += r[k]
            errors = len(r["lost"]) + len(r["added"]) + len(r["headings"])
            bad += errors > 0
            plain = plain_text(pdf)
            row = {"name": name, "errors": errors, "seconds_single": t_single, "seconds_md": t_md, "tokens": count_tokens(md),
                   "chars": len(md), "plain_tokens": count_tokens(plain) if plain else 0, "plain_chars": len(plain or ""),
                   **{k: r[k] for k in ("words", "contents", "repeated", "head", "dots")}}
            rows.append(row)
            if errors:
                print(f"{'(a document)' if args.no_text else name}: {len(r['lost'])} pieces lost, {len(r['added'])} added, "
                      f"{len(r['headings'])} differences in the headings")
                for what in ("lost", "added", "headings"):
                    for e in [] if args.no_text else r[what][:args.show]:
                        print(f"    {what}: {str(e)[:300]}")
    print(f"{len(rows)} documents, {reasons['words']} words and signs; {bad} documents with errors"
          + (f"; {refused} not converted" if refused else ""))
    print("left out on purpose: " + ", ".join(f"{reasons[k]} {k}" for k in ("contents", "repeated", "head", "dots")))
    with_plain = [r for r in rows if r["plain_tokens"] >= 100]
    for what in ("tokens", "chars"):
        if with_plain:
            shares = [r[what] / r[f"plain_{what}"] for r in with_plain]
            print(f"{what} against pdftotext ({len(shares)} documents): median {statistics.median(shares):.3f}, worst {max(shares):.3f}, "
                  f"together {sum(r[what] for r in with_plain) / sum(r[f'plain_{what}'] for r in with_plain):.3f}")
    print(f"time: --single {sum(r['seconds_single'] for r in rows):.1f} s, --md {sum(r['seconds_md'] for r in rows):.1f} s")
    if args.json:
        args.json.write_text(json.dumps(rows, indent=1), encoding="utf-8")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
