"""BM25 over the stems of the words. src/word_search.cpp does the same in the program."""

from __future__ import annotations

import math
from collections import Counter, defaultdict

from htpd_reader.retriever import stem
from htpd_reader.tokens import STOPWORDS, plain_words

K, B = 1.2, 0.6


def stems(text: str) -> list[str]:
    return [stem(w) for w in plain_words(text) if w not in STOPWORDS]


class WordSearch:
    def __init__(self, texts: list[list[str]]) -> None:
        self.length = [len(t) for t in texts]
        self.usual = sum(self.length) / max(1, len(texts))
        self.places: dict[str, list[tuple[int, int]]] = defaultdict(list)   # word -> (passage, how often)
        for i, words in enumerate(texts):
            for word, n in Counter(words).items():
                self.places[word].append((i, n))
        self.weight = {w: math.log(1 + (len(texts) - len(p) + 0.5) / (len(p) + 0.5)) for w, p in self.places.items()}

    def rank(self, question: list[str]) -> list[int]:
        score: dict[int, float] = defaultdict(float)
        for word in dict.fromkeys(question):
            for i, n in self.places.get(word, ()):
                score[i] += self.weight[word] * n * (K + 1) / (n + K * (1 - B + B * self.length[i] / self.usual))
        return sorted(score, key=lambda i: -score[i])
