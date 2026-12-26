"""Real scientific articles, scored against the text of their publisher.

    fetch(listed())                              downloads what is missing of articles.list
    score(truth(xml), htpd, tokens)              the numbers, and what was not found

PubMed Central has every article of articles.list twice: as the PDF of the publisher, and as XML in which each
heading, paragraph and table cell of the same text is marked. The XML is the truth:

    art_heads / art_heads_ok     headings of the text, and those that are a heading of the file (numbers ignored)
    art_heads_false              headings of the file that are no title of the article
    art_paras / art_paras_ok     paragraphs of twelve words or more, and those that stand whole in one block of the
                                 file: at least 85 % of their runs of four words
    art_cells / art_cells_ok     table cells with text, and those found in the right row
    art_tables / art_tables_ok   tables, and those with at least 90 % of their cells found
    art_signs / art_signs_ok     special signs of the article (± × ° ≤ μ β ...), and those of them that the file has
    art_signs_extra              special signs that the file has more often than the article (in a figure, for example)

`tokens` is the word rule of run_bench.py (passed in, so there is no import cycle).
"""

from __future__ import annotations

import hashlib
import re
import sys
import unicodedata
import urllib.request
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from xml.etree import ElementTree

from layout_score import SYNTHETIC
from table_score import plain, split_row

HERE = Path(__file__).resolve().parent
LIST = HERE / "articles.list"
FOLDER = HERE.parents[1] / "build" / "articles"
SOURCE = "https://pmc-oa-opendata.s3.amazonaws.com/{name}/{name}.{kind}"

# Parts of a paragraph that are no running text, or that the XML writes in another way than the page.
NOT_TEXT = {"table-wrap", "table-wrap-group", "fig", "fig-group", "boxed-text", "supplementary-material",
            "disp-formula", "disp-formula-group", "inline-formula", "tex-math"}
# Titles that publishers print although the XML does not always hold them.
PRINTED = ("Abstract", "Keywords", "Introduction", "References", "Appendix", "Abbreviations", "Acknowledgments",
           "Acknowledgements", "Acknowledgment", "Acknowledgement", "Funding", "Consent", "Disclosures",
           "Author Contributions", "Competing Interests", "Conflict of Interest", "Conflicts of Interest",
           "Conflict of Interest Statement", "Declaration of Competing Interest", "Data Availability",
           "Data Availability Statement", "Ethics Statement", "Ethical Approval", "Publisher's Note",
           "Supplementary Material", "Supplementary Information", "Supporting Information")
# Signs that a PDF may store under a wrong code, or under none: Greek letters, signs of mathematics and of units.
SIGNS = frozenset("αβγδεζηθικλμνξπρστυφχψωΓΔΘΛΞΠΣΦΨΩ±×÷·≤≥≠≈≡∞∂∇∫√∈∝→←↑↓°′†‡")
# The same sign under another code (what NFKC does not know).
SAME = str.maketrans("∆∑∏⋅∙º˚∘◦⩽⩾✕", "ΔΣΠ··°°°°≤≥×")
NUMBER = re.compile(r"^(?:(?:\d+(?:\.\d+)*|[IVX]+|[A-Z])\.|\d+(?:\.\d+)*)\s+")
PART = re.compile(r" - pages? \d+(?:-\d+)?$")   # "Introduction - pages 3-4": a part cut by pages, no title


def listed() -> list[tuple[str, str, dict[str, str]]]:
    """(name, part, {"pdf": SHA-256, "xml": SHA-256}) of every article of articles.list."""
    rows = [line.split() for line in LIST.read_text(encoding="utf-8").splitlines() if line and line[0] != "#"]
    return [(name, part, {"pdf": pdf, "xml": xml}) for name, part, pdf, xml, _licence in rows]


def fetch(articles, folder: Path = FOLDER, source: str = SOURCE) -> int:
    """Downloads the files that are missing. A file that is not the one of the list is not kept.
    Returns the number of files that could not be had."""
    def get(job: tuple[Path, str, str]) -> bool:
        path, url, sha = job
        if path.exists() and hashlib.sha256(path.read_bytes()).hexdigest() == sha:
            return True
        try:
            with urllib.request.urlopen(url, timeout=60) as answer:
                data = answer.read()
        except OSError as error:
            print(f"MISSING {path.name}: {error}", file=sys.stderr)
            return False
        if hashlib.sha256(data).hexdigest() != sha:
            print(f"WRONG FILE {path.name}: its SHA-256 is not the one in {LIST.name}", file=sys.stderr)
            return False
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return True

    jobs = [(folder / part / f"{name}.{kind}", source.format(name=name, kind=kind), sha)
            for name, part, files in articles for kind, sha in files.items()]
    with ThreadPoolExecutor(8) as pool:
        return list(pool.map(get, jobs)).count(False)


# ---------------------------------------------------------------------------------------------
# The truth


def kind_of(element) -> str:
    return element.tag.split("}")[-1]


def text_of(element, skip=NOT_TEXT) -> str:
    parts = [element.text or ""]
    for child in element:
        if kind_of(child) not in skip:
            parts.append(text_of(child, skip))
        parts.append(child.tail or "")
    return "".join(parts)


def flat(element, skip=NOT_TEXT) -> str:
    return " ".join(text_of(element, skip).split())


def grid(table) -> list[list[str]]:
    """The rows of a table; the cells that a wide or a tall cell covers are empty."""
    rows: list[list[str]] = []
    covered: set[tuple[int, int]] = set()
    for r, tr in enumerate(e for e in table.iter() if kind_of(e) == "tr"):
        row: list[str] = []
        for td in tr:
            if kind_of(td) not in ("td", "th"):
                continue
            while (r, len(row)) in covered:
                row.append("")
            wide, tall = int(td.get("colspan") or 1), int(td.get("rowspan") or 1)
            covered |= {(r + k, len(row) + c) for k in range(1, tall) for c in range(wide)}
            row += [flat(td, {"tex-math"})] + [""] * (wide - 1)
        while (r, len(row)) in covered:
            row.append("")
        rows.append(row)
    return rows


def truth(xml: bytes) -> dict:
    root = ElementTree.fromstring(xml)
    headings: list[str] = []
    paragraphs: list[str] = []

    def walk(element) -> None:
        for child in element:
            kind = kind_of(child)
            if kind == "title" and kind_of(element) == "sec" and flat(child):
                headings.append(flat(child))
            elif kind == "p" and len(flat(child).split()) >= 12:
                paragraphs.append(flat(child))
            elif kind in ("sec", "list", "list-item", "disp-quote", "def-list"):
                walk(child)

    for body in root.iter():
        if kind_of(body) == "body":
            walk(body)
            break
    return {"headings": headings, "paragraphs": paragraphs, "signs": signs(text_of(root, {"tex-math"})),
            "titles": [flat(e) for e in root.iter() if kind_of(e) in ("title", "article-title")],
            "tables": [grid(e) for e in root.iter() if kind_of(e) == "table"]}


# ---------------------------------------------------------------------------------------------
# The numbers


def cell_key(cell: str) -> str:
    """Spaces, the form of a dash and the case do not matter in a cell; nor do the stars of a footnote."""
    cell = unicodedata.normalize("NFKC", plain(cell)).lower()
    return re.sub(r"[\s\u200b\u00ad*]", "", re.sub(r"[\u2010-\u2015\u2212]", "-", cell))


def letters(title: str) -> str:
    """The letters and digits of a title without its number: a bullet, or a word broken at the end of a line,
    makes no other title."""
    title = NUMBER.sub("", unicodedata.normalize("NFKC", title))
    return "".join(c for c in title.casefold() if c.isalnum())


def signs(text: str) -> Counter:
    """How often each special sign stands in a text, whatever its code."""
    return Counter(c for c in unicodedata.normalize("NFKC", text.translate(SAME)) if c in SIGNS)


def false_titles(truth: dict, have: Counter) -> set[str]:
    """Those of the titles of a file (their letters) that are no title of the article, and no part of one."""
    known = {letters(title) for title in (*truth["titles"], *PRINTED)}
    return {title for title in have.keys() - known
            if len(title) <= 12 or not any(len(other) > 12 and (other.startswith(title) or title.startswith(other))
                                           for other in known)}


def cells_in_their_row(tables, rows, key) -> list[tuple[int, int]]:
    """For each table of the truth: its cells with text, and those found in the right row of the file. The rows of the
    truth and of the file go in pairs, the pair that shares the most cells first. `key`: what must be equal in a cell."""
    rows = [Counter(filter(None, map(key, row))) for row in rows]
    rows_with = defaultdict(set)
    for r, row in enumerate(rows):
        for cell in row:
            rows_with[cell].add(r)
    tables = [[Counter(filter(None, map(key, row))) for row in table] for table in tables]
    tables = [[row for row in table if row.total() > 1] for table in tables]   # one cell over the whole table: a line of text
    pairs = sorted((-(row & rows[r]).total(), t, k, r) for t, table in enumerate(tables) for k, row in enumerate(table)
                   for r in set().union(*(rows_with[cell] for cell in row)))
    paired, found = set(), Counter()
    for shared, t, k, r in pairs:
        if (t, k) not in paired and r not in paired:
            paired |= {(t, k), r}
            found[t] -= shared
    return [(sum(row.total() for row in table), found[t]) for t, table in enumerate(tables)]


def score(truth: dict, h, tokens) -> tuple[dict, dict]:
    s = Counter(dict.fromkeys(("art_heads", "art_heads_ok", "art_heads_false", "art_paras", "art_paras_ok",
                               "art_cells", "art_cells_ok", "art_tables", "art_tables_ok",
                               "art_signs", "art_signs_ok", "art_signs_extra"), 0))
    # headings
    want = Counter(map(letters, truth["headings"]))
    have = Counter(letters(title) for _depth, title in h.contents
                   if not SYNTHETIC.match(title) and not PART.search(title))
    s["art_heads"] = want.total()
    s["art_heads_ok"] = (want & have).total()
    false = false_titles(truth, have)
    s["art_heads_false"] = sum(have[title] for title in false)

    # paragraphs
    def runs(text: str) -> set[tuple[str, ...]]:
        words = tokens(text)
        return {tuple(words[i:i + 4]) for i in range(len(words) - 3)}

    blocks_with = defaultdict(set)
    for b, (_kind, lines) in enumerate(h.units):
        for run in runs(" ".join(line for _page, line in lines)):
            blocks_with[run].add(b)
    cut = []
    for text in truth["paragraphs"]:
        wanted = runs(text)
        found = Counter(b for run in wanted for b in blocks_with.get(run, ()))
        if max(found.values(), default=0) < 0.85 * len(wanted):
            cut.append(text)
    s["art_paras"] = len(truth["paragraphs"])
    s["art_paras_ok"] = s["art_paras"] - len(cut)

    # tables
    rows = [split_row(line) for block in h.table_blocks for _page, line in block]
    for cells, found in cells_in_their_row(truth["tables"], rows, cell_key):
        s["art_cells"] += cells
        s["art_cells_ok"] += found
        s["art_tables"] += cells > 0
        s["art_tables_ok"] += cells > 0 and found >= 0.9 * cells

    # signs
    want_signs = truth["signs"]
    have_signs = signs("\n".join(line for _kind, lines in h.units for _page, line in lines))
    s["art_signs"] = want_signs.total()
    s["art_signs_ok"] = (want_signs & have_signs).total()
    s["art_signs_extra"] = (have_signs - want_signs).total()
    return dict(s), {
        "art_heads_missing": [title for title in truth["headings"] if letters(title) not in have],
        "art_heads_false_titles": [title for _depth, title in h.contents if letters(title) in false],
        "art_paras_cut": [text[:90] for text in cut],
        "art_signs_missing": [f"{sign} {n}" for sign, n in (want_signs - have_signs).most_common()]}
