"""Cuts a text into the word pieces that a BERT network knows. src/word_pieces.cpp does the same in the program."""

from __future__ import annotations

import json
import unicodedata
from pathlib import Path

UNKNOWN, START, END = 100, 101, 102   # [UNK], [CLS], [SEP] in the list of BERT
LONGEST_WORD = 100


class WordPieces:
    """Small letters, no accents, every sign alone; then for each word the longest known piece first."""

    def __init__(self, pieces: list[str] | dict[str, int], unknown: int | None = UNKNOWN) -> None:
        """`unknown`: the number of a word without known pieces; None leaves such a word out."""
        self.number = pieces if isinstance(pieces, dict) else {p: i for i, p in enumerate(pieces)}
        self.unknown = unknown
        self.known: dict[str, list[int]] = {}

    @staticmethod
    def of_judge(folder: Path) -> WordPieces:
        return WordPieces([line.rstrip("\n") for line in open(folder / "vocab.txt", encoding="utf-8")])

    @staticmethod
    def of_finder(folder: Path) -> WordPieces:
        return WordPieces(json.loads((folder / "tokenizer.json").read_text(encoding="utf-8"))["model"]["vocab"], None)

    @staticmethod
    def words(text: str) -> list[str]:
        out: list[str] = []
        word = ""
        for c in unicodedata.normalize("NFD", text.lower()):
            kind = unicodedata.category(c)
            if kind == "Mn" or c in "\x00\ufffd":
                continue
            space = c.isspace() or kind in ("Cc", "Cf")
            alone = kind[0] == "P" or c in "$+<=>^`|~" or "\u4e00" <= c <= "\u9fff"
            if not space and not alone:
                word += c
                continue
            if word:
                out.append(word)
                word = ""
            if alone:
                out.append(c)
        return out + [word] if word else out

    def of_word(self, word: str) -> list[int]:
        if word not in self.known:
            self.known[word] = self._cut(word)
        return self.known[word]

    def _cut(self, word: str) -> list[int]:
        out: list[int] = []
        start = 0
        while start < len(word):
            end = len(word)
            before = "##" if start else ""
            while end > start and before + word[start:end] not in self.number:
                end -= 1
            if end == start or len(word) > LONGEST_WORD:
                return [] if self.unknown is None else [self.unknown]
            out.append(self.number[before + word[start:end]])
            start = end
        return out

    def cut(self, text: str) -> list[int]:
        return [i for word in self.words(text) for i in self.of_word(word)]
