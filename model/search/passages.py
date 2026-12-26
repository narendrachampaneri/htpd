"""Cuts a document into passages: the pieces of text that the search network reads and that `htpd ask` hands out.

src/passages.cpp does the same in the program. The network learned from passages cut in this way, so both files change
together, and only with a new training.

A passage holds up to 70 words and signs of one section. Short paragraphs and the items of a list stand together, one
per line, until the passage is full; a line that ends with ":" keeps what follows it. A long paragraph is cut between
sentences, a table and a listing between lines. A piece of a table knows the row that names its columns.
"""

from __future__ import annotations

import re
from dataclasses import dataclass

from htpd_reader.tokens import count_tokens

SIZE = 70
SENTENCE_END = re.compile(r'(?<=[.!?;:])\s+(?=[A-Z0-9“"(•\-])')


@dataclass
class Passage:
    section: str    # the id of its section
    title: str      # the titles from the top of the document down to the section, " > " between them
    page: int
    text: str
    head: str = ""  # the row above that names the columns, for a piece of a table

    def for_network(self) -> str:
        """What the network reads: the title of the section, the names of the columns, the text."""
        return self.title.split(" > ")[-1] + ". " + (self.head + " " if self.head else "") + self.text


def pieces(parts: list[str], size: int, between: str) -> list[str]:
    """Puts parts together, one after the other, as long as they are not longer than `size` together."""
    out: list[str] = []
    open_: list[str] = []
    n = 0
    for part in parts:
        k = count_tokens(part)
        if open_ and n + k > size:
            out.append(between.join(open_))
            open_, n = [], 0
        open_.append(part)
        n += k
    return out + [between.join(open_)] if open_ else out


def cut(bundle, size: int = SIZE) -> list[Passage]:
    out: list[Passage] = []
    for section in bundle.sections:
        title = " > ".join(bundle.path_titles(section))
        lines: list[str] = []   # the passage that is being filled
        n = page = 0

        def close() -> None:
            nonlocal lines, n
            if lines:
                out.append(Passage(section.id, title, page, "\n".join(lines)))
            lines, n = [], 0

        for block in section.blocks:
            if block.kind == "figure":
                continue
            if block.kind == "paragraph":
                whole = count_tokens(block.text) <= size
                for text in [block.text] if whole else pieces(SENTENCE_END.split(block.text), size, " "):
                    k = count_tokens(text)
                    waits = bool(lines) and lines[-1].rstrip().endswith(":") and n < size * 0.6
                    if lines and n + k > size and not waits:
                        close()
                    if not lines:
                        page = block.page
                    lines.append(text)
                    n += k
                continue
            close()
            rows = block.text.split("\n")
            table = "|" in block.text
            for text in pieces((rows[1:] or rows) if table else rows, size, "\n"):
                out.append(Passage(section.id, title, block.page, text, rows[0] if table else ""))
        close()
    return out
