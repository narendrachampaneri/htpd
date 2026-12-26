"""Pictures of characters, each with the character that it shows: what model/train_signs.py learns from.

* Scientific articles (signs.list). PubMed Central has each of them as the PDF of the publisher and as XML. What a
  picture of the PDF shows is taken from the XML: the character between the same eight characters before it and the
  same eight behind it. So the truth never comes from the codes of the PDF, which can be wrong.
* Free fonts: the characters of TrueType files, printed into PDFs (this needs reportlab). They show the signs that
  are rare in articles.

The pictures are cut by build/cut_signs (cut_signs.cpp) with the code that the converter uses.
"""

from __future__ import annotations

import subprocess
import sys
import unicodedata
import urllib.request
from collections import Counter, defaultdict
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from pathlib import Path
from typing import NamedTuple
from xml.etree import ElementTree

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
LIST = ROOT / "model" / "signs.list"
CUT = ROOT / "build" / "cut_signs"
SOURCE = "https://pmc-oa-opendata.s3.amazonaws.com/{name}/{name}.{kind}"

# Characters that are drawn the same: for the network they are one, named by the first of them.
SAME = ("μµ", "°º˚∘◦", "·∙⋅‧", "~∼˜", "Δ∆", "Ω\u2126", "Σ∑", "Π∏", "βß", "εɛϵ", "∈∊", "φϕ", "-‐‑", "−–‒", "—―", "‘ʻ", "’ʼ", "AΑА", "BΒВ",
        "EΕЕ", "HΗН", "KΚК", "MΜМ", "NΝ", "OΟО", "PΡР", "TΤТ", "XΧХ", "ZΖ", "IΙІ", "oοо", "aа", "eе", "cс", "pр", "xх", "vν",
        "*∗", "/∕⁄", "|∣", "⟨\u2329〈", "⟩\u232a〉", "•●", "→⟶", "←⟵", "↔⟷", "≤⩽", "≥⩾", "×✕", "∥‖", "γɣ")
STANDS_FOR = {c: group[0] for group in SAME for c in group}
# Two texts are also the same when they differ in the form of a dash or of a quotation mark.
COMPARED = str.maketrans(STANDS_FOR | dict.fromkeys("‐‑‒–—−", "-") | dict.fromkeys("’‘ʼʻ", "'") | dict.fromkeys("“”", '"'))
AROUND = 8          # characters before and behind a character that must be the same in both texts
AGREED = 0.8        # of the places of a picture must show the same character

# What is printed of a font: Latin, Greek and Cyrillic letters, and the signs of text and of mathematics. Not the
# letters that look like a Greek one: one picture cannot be learned under two names.
PRINTED = [chr(c) for first, last in ((0x21, 0x7E), (0xA1, 0x17F), (0x391, 0x3F6), (0x410, 0x44F), (0x2010, 0x2044),
                                      (0x2190, 0x21D4), (0x2200, 0x22A5), (0x2308, 0x230B), (0x25A0, 0x2666),
                                      (0x2713, 0x2718), (0x27E8, 0x27F7), (0x2A7D, 0x2A7E), (0xFB00, 0xFB04))
           for c in range(first, last + 1) if chr(c) not in "ĸГПФкфϴ"]


class Shape(NamedTuple):
    font: str
    code: str                     # what the PDF says, "" when it has no code
    sign: str                     # what the converter would write in its place, "" for nothing
    picture: np.ndarray | None    # 24 x 24 numbers, 0 to 255; None when it cannot be seen as a whole
    shown: str                    # the character that it shows, "" when that is not certain


def articles(part: str) -> list[str]:
    lines = (line.split() for line in LIST.read_text(encoding="utf-8").splitlines() if line[0] != "#")
    return [name for kind, *names in lines if kind == part for name in names]


def fetch(names: list[str], folder: Path) -> None:
    """Downloads what is missing of the articles: about 3 MB each."""
    def get(job: tuple[str, str]) -> None:
        name, kind = job
        path = folder / f"{name}.{kind}"
        if path.exists():
            return
        try:
            with urllib.request.urlopen(SOURCE.format(name=name, kind=kind), timeout=60) as answer:
                path.write_bytes(answer.read())
        except OSError as error:
            print(f"MISSING {path.name}: {error}", file=sys.stderr)

    folder.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(8) as pool:
        list(pool.map(get, ((name, kind) for name in names for kind in ("pdf", "xml"))))


def cut(pdf: Path) -> tuple[list[Shape], list[list[int]]]:
    """The different characters of a PDF, and for each page the numbers of its characters in their order."""
    character = lambda code: "" if code == "0" else chr(int(code, 16))
    shapes, pages = [], []
    out = subprocess.run([CUT, pdf], capture_output=True, check=False).stdout.decode("utf-8", "replace")
    for kind, *fields in (line.split(" ") for line in out.split("\n")):
        if kind == "SHAPE":
            font, code, sign, ink = fields
            picture = None if ink == "-" else np.frombuffer(bytes.fromhex(ink), np.uint8)
            shapes.append(Shape(font, character(code), character(sign), picture, ""))
        elif kind == "PAGE":
            pages.append([int(number) for number in fields])
    return shapes, pages


def text_of(element: ElementTree.Element) -> str:
    """The text of an element, without the TeX source of its formulas."""
    if element.tag.split("}")[-1] == "tex-math":
        return ""
    return (element.text or "") + "".join(text_of(child) + (child.tail or "") for child in element)


def compared(c: str) -> str:
    """A character as it is compared: "" for a space or an accent, "fi" for a ligature."""
    return "".join(p for p in unicodedata.normalize("NFKC", c.translate(COMPARED)).translate(COMPARED)
                   if not p.isspace() and unicodedata.category(p) not in ("Cf", "Mn"))


def name_shapes(shapes: list[Shape], pages: list[list[int]], text: str) -> list[Shape]:
    """The shapes with the character that `text`, the text of the publisher, has in their places."""
    truth, meant = "", []           # the text as it is compared, and for each character the one it comes from
    for c in text:
        for p in compared(c):
            truth += p
            meant.append(c)
    after = defaultdict(list)       # eight characters -> the places right behind them
    for i in range(AROUND, len(truth)):
        after[truth[i - AROUND:i]].append(i)

    votes = [Counter() for _ in shapes]
    forms = [compared(shape.code) if shape.code else "\0" for shape in shapes]   # "\0": like nothing else
    for page in pages:
        line, numbers = "", []
        for number in page:
            line += forms[number]
            numbers += [number if len(forms[number]) == 1 else None] * len(forms[number])
        for i in range(AROUND, len(line) - AROUND):
            if numbers[i] is None:
                continue
            behind = line[i + 1:i + 1 + AROUND]
            found = {meant[j] for j in after.get(line[i - AROUND:i], ()) if truth.startswith(behind, j + 1)}
            if len(found) == 1:
                votes[numbers[i]][found.pop()] += 1
    named = []
    for shape, vote in zip(shapes, votes):
        best, times = vote.most_common(1)[0] if vote else ("", 0)
        named.append(shape._replace(shown=best if vote and times >= AGREED * vote.total() else ""))
    return named


def read_article(paths: tuple[Path, Path]) -> tuple[list[Shape], str]:
    """The shapes of an article with what they show, and the text of the publisher."""
    pdf, xml = paths
    try:
        text = text_of(ElementTree.parse(xml).getroot())
    except (OSError, ElementTree.ParseError):
        return [], ""
    return name_shapes(*cut(pdf), text), text


def read_articles(part: str, folder: Path) -> list[tuple[list[Shape], str]]:
    names = articles(part)
    fetch(names, folder)
    with ProcessPoolExecutor() as pool:
        read = list(pool.map(read_article, ((folder / f"{n}.pdf", folder / f"{n}.xml") for n in names), chunksize=4))
    found = sum(text != "" for _shapes, text in read)
    if found < 0.9 * len(names):
        raise SystemExit(f"only {found} of {len(names)} articles of {LIST.name} could be read (see MISSING above)")
    return read


def print_font(job: tuple[Path, Path]) -> list[Shape]:
    """The characters of a TrueType font, printed into the PDF `out` and cut out of it again."""
    from reportlab.pdfbase import pdfmetrics
    from reportlab.pdfbase.ttfonts import TTFError, TTFont
    from reportlab.pdfgen.canvas import Canvas

    font, out = job
    try:
        face = TTFont(font.stem, str(font))
    except TTFError:
        return []   # outlines that reportlab does not know
    characters = [c for c in PRINTED if face.face.charToGlyph.get(ord(c))]
    pdfmetrics.registerFont(face)
    page = Canvas(str(out), pagesize=(700, 80 + len(characters) // 20 * 36))
    page.setFont(font.stem, 20)
    for i, c in enumerate(characters):
        page.drawString(30 + i % 20 * 32, 40 + i // 20 * 36, c)
    page.save()
    return [shape._replace(shown=shape.code) for shape in cut(out)[0]]


def read_fonts(fonts: Path, folder: Path) -> list[list[Shape]]:
    folder.mkdir(parents=True, exist_ok=True)
    jobs = [(font, folder / f"{font.stem}.font.pdf") for font in sorted(fonts.rglob("*.ttf"))]
    with ProcessPoolExecutor() as pool:
        return list(pool.map(print_font, jobs, chunksize=4))
