"""Scores the text that any tool makes of a PDF - Markdown or plain text - against the text of the publisher.

    score(truth(xml), read(text))   the numbers of one article (all are counts, so articles can be added up)

The scorer does not know which tool wrote a text, and it does not know the .htpd format. read() takes the marks of
all formats away (page marks, picture links, comments, tags, bold and italic) and finds the parts in the same way
for every tool:

    headings     lines that begin with one to six #
    blocks       lines with no empty line between them; a heading is a block of its own
    table rows   lines with a bar | between two cells, with or without bars at the ends; rows of HTML tables

    words / words_ok         words of the abstract and the text, and those found in the same order (longest common
                             subsequence)
    paras / paras_ok         paragraphs of twelve words or more, and those that stand in one piece: at least 85 % of
                             the paragraph with nowhere more than three words of other text in between
    paras_alone              paragraphs that are a block of their own: at least 85 % of the paragraph in one block, and
                             at least 85 % of the block (one can see where the paragraph begins and ends)
    heads / heads_ok         headings of the text, and those that are a heading of the output
    heads_false              headings of the output that are no title of the article
    cells / cells_ok         table cells with text, and those found in the right row
    tables / tables_ok       tables, and those with at least 90 % of their cells found
    signs / signs_ok         special signs (± × ° ≤ μ β ...), and those that the output has, too
    out_words / noise        words of the output, and those that no other source has, or not as often (see noise())
    out_heads, out_rows      headings and table rows of the output

What the XML writes in another way than the page is left out for every tool: formulas, and paragraphs that hold a
formula or a list (a paragraph is then no single piece on the page either).
"""

from __future__ import annotations

import html
import re
import unicodedata
from collections import Counter, defaultdict
from xml.etree import ElementTree

import articles
from articles import NOT_TEXT, SAME, kind_of, letters, signs

# ---------------------------------------------------------------------------------------------
# The output of a tool

COMMENT = re.compile(r"<!--.*?-->", re.S)                            # also the place of a picture or a formula
URL = r"(?:https?:|mailto:|#)(?:[^()\s]|\([^()\s]*\))*"
PICTURE = re.compile(r"!\[[^\]]*\]\([^()]*(?:\([^()]*\)[^()]*)*\)")
LINKS = [re.compile(r"\[([^\[\]]*)\]\(" + URL + r"\)"),                           # [text](address): the text stays
         re.compile(r"\[((?:[^\[\]]|\[[^\[\]]*\])*)\]\(" + URL + r"\)")]       # [see [12]](address)
MARK = re.compile(r"\[p \d+(?:, OCR)?\] ?")                              # where a page begins
CELL_END = re.compile(r"</t[dh]>\s*(?=<t[dh]\b)", re.I)
LINE_END = re.compile(r"</?(?:table|tr|p|div)\b[^<>]*>", re.I)
TAG = re.compile(r"</?(?:a|b|i|u|s|em|strong|mark|sup|sub|span|thead|tbody|tfoot|td|th|caption)\b[^<>]*>", re.I)
HEADING = re.compile(r"^ {0,3}#{1,6}[ \t]+(.*?)[ \t]*#*$")
FENCE = re.compile(r"^ {0,3}(?:```|~~~)")
BAR = re.compile(r"(?<!\\)\|")
RULE = re.compile(r"^\s*\|?\s*(?::?-{2,}:?\s*(?:\||$)\s*)+$|^-(?:\|-)+$")   # |---|---| or -|-|- : below the head of a table
# Signs of Markdown, and signs that nobody sees. They are taken out of both sides.
MARKUP = re.compile("[*_`~\\\\\u00ad\u200b-\u200d\u2060\ufeff]")
WORD = re.compile(r"[^\W\d_]+|\d+")


def words(text: str) -> list[str]:
    """Runs of letters and runs of digits. "word12" and "word 12" are the same (a raised number of a note);
    ligatures and case do not matter."""
    return WORD.findall(unicodedata.normalize("NFKC", MARKUP.sub("", text)).casefold())


def clean(text: str) -> str:
    """The text without the marks of any format."""
    text = PICTURE.sub("", COMMENT.sub("", text.replace("\r\n", "\n").replace("\f", "\n")))
    for link in LINKS:
        text = link.sub(r"\1", text)
    text = re.sub(r"<br\s*/?>", " ", CELL_END.sub(" | ", text), flags=re.I)
    return MARK.sub("", html.unescape(TAG.sub("", LINE_END.sub("\n", text))))


class Output:
    """What a tool wrote: its words with the block each stands in, its headings and its table rows."""

    def __init__(self) -> None:
        self.text = ""
        self.words: list[str] = []
        self.block: list[int] = []          # for each word the number of its block
        self.headings: list[str] = []
        self.rows: list[list[str]] = []


def read(text: str) -> Output:
    out = Output()
    out.text = clean(text)
    block, code = 0, False
    for line in out.text.split("\n"):
        if FENCE.match(line):
            code = not code
            continue
        heading = None if code else HEADING.match(line)
        if heading or not line.strip():
            block += 1
        found = words(line)
        out.words += found
        out.block += [block] * len(found)
        if heading:
            out.headings.append(MARKUP.sub("", heading.group(1)))
            block += 1
        elif BAR.search(line) and not RULE.match(line):
            out.rows.append(BAR.split(line))
    return out


# ---------------------------------------------------------------------------------------------
# The truth

# Elements inside a line. Every other element begins a new line or a new cell: no word goes on over its edge.
INLINE = {"xref", "sup", "sub", "italic", "bold", "sc", "underline", "overline", "strike", "roman", "sans-serif",
          "monospace", "styled-content", "named-content", "ext-link", "uri", "email", "abbrev"}
FORMULA = {"disp-formula", "disp-formula-group", "inline-formula", "math", "tex-math"}


def text_of(element, skip=NOT_TEXT) -> str:
    parts = [element.text or ""]
    for child in element:
        gap = "" if kind_of(child) in INLINE else " "
        parts += [gap, "" if kind_of(child) in skip else text_of(child, skip), gap, child.tail or ""]
    return "".join(parts)


def truth(xml: bytes) -> dict:
    root = ElementTree.fromstring(xml)
    text: list[str] = []
    paragraphs: list[list[str]] = []

    def walk(element) -> None:
        for child in element:
            kind = kind_of(child)
            if kind in ("title", "p"):
                found = words(text_of(child))
                text.extend(found)
                inside = {kind_of(e) for e in child.iter() if e is not child}
                if kind == "p" and len(found) >= 12 and not inside & (FORMULA | {"p", "list", "def-list"}):
                    paragraphs.append(found)
            elif kind not in NOT_TEXT:
                walk(child)

    abstracts = [e for e in root.iter() if kind_of(e) == "abstract" and not e.get("abstract-type")]
    for part in abstracts[:1] + [e for e in root.iter() if kind_of(e) == "body"][:1]:
        walk(part)
    return {**articles.truth(xml), "text": text, "paragraphs": paragraphs,
            "all": Counter(words(text_of(root, {"tex-math"})))}


# ---------------------------------------------------------------------------------------------
# The numbers

SHARE = 0.85   # of the words of a paragraph
GAP = 3        # words that may be missing, or be of another text, between two words of a paragraph
FAR = 12       # words of a paragraph that may be written in another way before it counts as broken off


def in_order(a: list[str], b: list[str]) -> int:
    """The length of the longest common subsequence of two lists of words (one bit for each word of a)."""
    places: dict[str, int] = defaultdict(int)
    for i, word in enumerate(a):
        places[word] |= 1 << i
    every = left = (1 << len(a)) - 1
    for word in b:
        hit = left & places.get(word, 0)
        if hit:
            left = ((left + hit) | (left - hit)) & every
    return len(a) - left.bit_count()


def runs(text: list[str]) -> list[tuple[str, ...]]:
    return [tuple(text[i:i + 4]) for i in range(len(text) - 3)]


def longest_piece(paragraph: list[str], places: dict, block: list[int] | None = None) -> tuple[int, int]:
    """How many words of a paragraph follow each other in the output, and where the last of them stands. Its runs of
    four words show the way, so a word that is written in another way (broken at the end of a line) does no harm.
    With `block`, the number of the block of each word, a piece ends where its block ends."""
    count = Counter(runs(paragraph))
    best = where = first = 0
    last = None
    for at, i in sorted((at, i) for i, run in enumerate(runs(paragraph)) if count[run] == 1 for at in places.get(run, ())):
        goes_on = (last and 0 < i - last[1] <= FAR and abs((at - last[0]) - (i - last[1])) <= GAP
                   and not (block and block[at] != block[last[0]]))
        first = first if goes_on else i
        if i + 4 - first > best:
            best, where = i + 4 - first, at
        last = at, i
    return best, where


def cell_key(cell: str) -> str:
    """What must be equal in a cell: its letters, digits and signs. Blanks, case, the form of a dash, bullets, stars of
    a note, a hyphen between two letters (often only the end of a line) and marks of a wide cell do not matter."""
    cell = re.sub(r"\[(?:>+|=)\]\s*$", "", cell)
    cell = re.sub(r"[•●○◦▪■]|(?<!\S)·(?=\s)", " ", cell)
    cell = unicodedata.normalize("NFKC", MARKUP.sub("", cell).translate(SAME)).casefold()
    cell = re.sub(r"\s", "", re.sub(r"[\u2010-\u2015\u2212]", "-", cell))
    return re.sub(r"(?<=[^\W\d_])-(?=[^\W\d_])", "", cell)


def score(truth: dict, out: Output) -> dict[str, int]:
    places = defaultdict(list)
    for at, run in enumerate(runs(out.words)):
        places[run].append(at)
    size = Counter(out.block)
    whole = alone = 0
    for paragraph in truth["paragraphs"]:
        enough = SHARE * len(paragraph)
        whole += longest_piece(paragraph, places)[0] >= enough
        piece, at = longest_piece(paragraph, places, out.block)
        alone += piece >= enough and len(paragraph) >= SHARE * size[out.block[at]]
    want, titles = Counter(map(letters, truth["headings"])), Counter(map(letters, out.headings))
    tables = articles.cells_in_their_row(truth["tables"], out.rows, cell_key)
    return {"words": len(truth["text"]), "words_ok": in_order(truth["text"], out.words),
            "paras": len(truth["paragraphs"]), "paras_ok": whole, "paras_alone": alone,
            "heads": want.total(), "heads_ok": (want & titles).total(),
            "heads_false": sum(titles[title] for title in articles.false_titles(truth, titles)),
            "out_heads": len(out.headings),
            "cells": sum(cells for cells, _found in tables), "cells_ok": sum(found for _cells, found in tables),
            "tables": sum(cells > 0 for cells, _found in tables),
            "tables_ok": sum(cells > 0 and found >= 0.9 * cells for cells, found in tables),
            "out_rows": len(out.rows),
            "signs": truth["signs"].total(), "signs_ok": (truth["signs"] & signs(MARKUP.sub("", out.text))).total()}


def noise(out: Output, sources: list[Counter]) -> int:
    """How many words of the output no source has, or not as often: words made up or broken, and text written twice.
    The sources are the publisher's XML and the plain text that other programs read from the same PDF."""
    known = Counter()
    for source in sources:
        known |= source
    return (Counter(out.words) - known).total()
