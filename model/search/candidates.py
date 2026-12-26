"""The candidates for a question: the best passages of a word search and of the finder. The judge reads only these.

`Search::rank` in src/ask.cpp does the same in the program.
"""

from __future__ import annotations

from pathlib import Path

import numpy as np

from htpd_reader import open_bundle

from .passages import Passage, cut
from .word_pieces import WordPieces
from .word_search import WordSearch, stems

FROM_EACH = 100      # candidates from each of the two lists
FUSE = 30            # a passage at place n (from 0) of a list gets 1 / (FUSE + n)
BESIDE = 0.3         # and it comes nearer to its better neighbour by this share of what lies between them


def with_neighbours(score: dict[int, float], sections: list[str]) -> list[int]:
    """The passages, best first, together with the neighbours of each in its section: what answers a question often stands
    beside the passage that has its words."""
    def beside(i: int) -> list[int]:
        return [j for j in (i - 1, i + 1) if 0 <= j < len(sections) and sections[j] == sections[i]]

    def lifted(i: int) -> float:
        own = score.get(i, 0.0)
        return own + BESIDE * (max([own, *(score.get(j, 0.0) for j in beside(i))]) - own)

    order = sorted(score, key=lambda i: -score[i])
    order += dict.fromkeys(j for i in order for j in beside(i) if j not in score)
    return sorted(order, key=lambda i: -lifted(i))


class Finder:
    """A table with some numbers for every word piece. The sum over a text says what the text is about."""

    def __init__(self, folder: Path, table: np.ndarray) -> None:
        self.pieces = WordPieces.of_finder(folder)
        self.table = table

    def meaning(self, texts: list[list[int]]) -> np.ndarray:
        out = np.stack([self.table[t].sum(0) if t else np.zeros(self.table.shape[1], np.float32) for t in texts])
        return out / (np.linalg.norm(out, axis=1, keepdims=True) + 1e-9)


class Document:
    def __init__(self, file: Path, finder: Finder) -> None:
        self.passages: list[Passage] = cut(open_bundle(str(file)))
        self.sections = [p.section for p in self.passages]
        self.texts = [p.for_network() for p in self.passages]
        self.finder = finder
        self.pieces = [finder.pieces.cut(t) for t in self.texts]
        self.words = WordSearch([stems(p.text) + stems(p.head) + stems(p.title.split(" > ")[-1]) for p in self.passages])
        self.meaning = finder.meaning(self.pieces)

    def candidates(self, question: str, from_each: int = FROM_EACH) -> list[int]:
        """The numbers of the passages, the most promising first."""
        by_words = self.words.rank(stems(question))[:from_each]
        near = self.meaning @ self.finder.meaning([self.finder.pieces.cut(question)])[0]
        by_meaning = [int(i) for i in np.argsort(-near)[:from_each]]
        score: dict[int, float] = {}
        for ranked in (by_words, by_meaning):
            for n, i in enumerate(ranked):
                score[i] = score.get(i, 0.0) + 1 / (FUSE + n)
        return with_neighbours(score, self.sections)
