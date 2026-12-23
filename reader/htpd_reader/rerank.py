"""The re-ranker: a small learned model that puts the best of the found sections first.

The retriever finds about 20 candidate sections for a question. The re-ranker
looks at each candidate more closely than word search can, with a few numbers
(features) that a person would also look at:

* how high word search, the tree and the fusion ranked it;
* how much of the question (weighted by how rare its words are) the section
  holds, and how much its best single line or table row holds - word for word,
  and by the stems of the words ("interrupts" for "interrupt");
* how good its best single line is when a long line counts less (a table row
  that holds a whole description has a word of many questions by chance), and
  whether a cell of a table is just what the question names;
* whether the specific terms of the question (register names, acronyms)
  stand in it, and whether word pairs of the question stand in it in order;
* how much of the question its title holds and how much of its title the
  question holds, whether the question names its number, how long and how deep
  it is, whether it is a list of contents.

A few small neural networks (one hidden layer each, their scores averaged)
turn these into one score. Their weights are trained by
`model/train_reranker.py` on questions made from training manuals only, and
stored in `rerank.json` next to this file. Running it needs only the
Python standard library (the skill has no packages), and a few milliseconds.
"""

from __future__ import annotations

import json
import math
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Iterable

from .bundle import Node
from .tokens import STOPWORDS, question_words, technical_tokens

WEIGHTS = Path(__file__).resolve().parent / "rerank.json"

FEATURES = (
    "words_rank", "tree_rank", "fused_rank", "bm25", "text_cover", "line_cover", "table_line",
    "terms_in", "pairs_in", "title_cover", "number_named", "length", "depth", "contents",
    "stem_cover", "stem_line", "passage", "cell_match", "title_asked",
)

_PASSAGE = FEATURES.index("passage")
LINE_WORDS = 25  # a usual line: a longer one counts less (the length rule of BM25, over lines)


def _rank(r: int | None) -> float:
    return 1.0 / r if r else 0.0


@dataclass
class _Line:
    words: set[str]  # its tokens, with the names of its columns and the merged cells it lies under
    stems: set[str]
    length: int  # tokens of the line itself
    is_row: bool


@dataclass
class _Section:
    seq: list[str]  # the tokens of title and text, in order
    words: set[str]
    stems: set[str]
    title: list[str]  # stems of the words of the title, without stopwords and numbers
    lines: list[_Line]
    cells: set[frozenset[str]]  # the short cells of its tables, as stems


class Features:
    """The features of the candidates of one retrieval."""

    def __init__(self, retriever: Any):
        self.r = retriever
        self.index = {s.id: i for i, s in enumerate(retriever.sections)}
        self._node_cache: dict[str, _Section] = {}
        self._stem: dict[str, str] = {}
        self._by_stem: dict[str, list[str]] | None = None
        self._weight: dict[str, float] = {}

    def _stems(self, tokens: Iterable[str]) -> list[str]:
        from .retriever import stem

        out = []
        for t in tokens:
            s = self._stem.get(t)
            if s is None:
                s = self._stem[t] = stem(t) if t.isalpha() else t
            out.append(s)
        return out

    def _stem_weight(self, s: str) -> float:
        """The IDF of a stem: how few sections hold a word with it. One that none holds counts like the rarest."""
        got = self._weight.get(s)
        if got is None:
            index = self.r.word_index
            if self._by_stem is None:
                self._by_stem = {}
                for t, st in zip(index.postings, self._stems(index.postings)):
                    self._by_stem.setdefault(st, []).append(t)
            n = len({i for t in self._by_stem.get(s, []) for i, _ in index.postings[t]}) or 1
            got = self._weight[s] = math.log(1 + (index.n - n + 0.5) / (n + 0.5))
        return got

    def _node(self, node: Node) -> _Section:
        got = self._node_cache.get(node.id)
        if got is None:
            from .answer import pieces  # late import: answer imports ask, which imports this module

            title = self.r.tokens(node.title)
            seq = title + self.r.tokens(node.text)
            lines, cells = [], set()
            for ln in pieces(node):
                own = self.r.tokens(ln.text)
                words = set(own)
                for more in (ln.header, ln.over):
                    if more:
                        words |= set(self.r.tokens(more))
                lines.append(_Line(words, set(self._stems(words)), len(own), ln.kind == "row"))
                if ln.kind == "row":
                    cells |= {frozenset(self._stems(self.r.tokens(c))) for c in ln.text.split(" | ")}
            got = _Section(seq, set(seq), set(self._stems(set(seq))),
                           self._stems(t for t in title if t not in STOPWORDS and not t.replace(".", "").isdigit()),
                           lines, {c for c in cells if 0 < len(c) <= 6})
            if len(self._node_cache) < 5000:
                self._node_cache[node.id] = got
        return got

    def of(self, question: str, candidates: list[Any]) -> list[list[float]]:
        from .retriever import _SECTION_REF, specific_terms

        r = self.r
        idf = r.word_index.idf
        top_idf = max(idf.values(), default=1.0)
        q_seq = question_words(question, r.tokens)
        q_tokens = list(dict.fromkeys(q_seq))
        weights = {t: idf.get(t, top_idf) for t in q_tokens}
        total = sum(weights.values()) or 1.0
        pairs = {(a, b) for a, b in zip(q_seq, q_seq[1:])}
        terms = {w.lower() for term in specific_terms(question) for w in technical_tokens(term)}
        named = {m.group(1).lower() for m in _SECTION_REF.finditer(question)}
        bm25 = r.word_index.scores(r.search_words(question))
        best_bm25 = max((bm25.get(self.index.get(c.node.id, -1), 0.0) for c in candidates), default=0.0) or 1.0
        asked = {s: self._stem_weight(s) for s in dict.fromkeys(self._stems(q_tokens))}
        asked_total = sum(asked.values()) or 1.0

        def stem_cover(stems: Iterable[str]) -> float:
            return sum(w for s, w in asked.items() if s in stems) / asked_total

        out = []
        for rank, c in enumerate(candidates, 1):
            node = c.node
            sec = self._node(node)
            title_words = set(r.tokens(node.title))
            best_line, table = 0.0, 0.0
            best_stems, passage = 0.0, 0.0
            for ln in sec.lines:
                if asked.keys().isdisjoint(ln.stems):
                    continue  # no word of the question, in no form
                cover = sum(w for t, w in weights.items() if t in ln.words) / total
                if cover > best_line:
                    best_line, table = cover, 1.0 if ln.is_row else 0.0
                cover = stem_cover(ln.stems)
                best_stems = max(best_stems, cover)
                passage = max(passage, cover / (1 + 1.2 * (0.25 + 0.75 * ln.length / LINE_WORDS)))
            title_weights = {s: self._stem_weight(s) for s in sec.title}
            seq_pairs = set(zip(sec.seq, sec.seq[1:])) if pairs else set()
            out.append([
                _rank(c.ranks.get("words")),
                _rank(c.ranks.get("tree")),
                1.0 / rank,
                bm25.get(self.index.get(node.id, -1), 0.0) / best_bm25,
                sum(w for t, w in weights.items() if t in sec.words) / total,
                best_line,
                table * best_line,
                (sum(1 for t in terms if t in sec.words) / len(terms)) if terms else 0.0,
                (len(pairs & seq_pairs) / len(pairs)) if pairs else 0.0,
                sum(w for t, w in weights.items() if t in title_words) / total,
                1.0 if (node.number or "").lower() in named else 0.0,
                math.log1p(len(sec.seq)) / 10.0,
                (node.level or 1) / 10.0,
                1.0 if any(k in node.title.lower() for k in ("contents", "index", "revision history",
                                                                  "change history")) else 0.0,
                stem_cover(sec.stems),
                best_stems,
                passage,
                max((stem_cover(cell) for cell in sec.cells if all(s in asked for s in cell)), default=0.0),
                (sum(w for s, w in title_weights.items() if s in asked) / sum(title_weights.values()))
                if title_weights else 0.0,
            ])
        best_passage = max((row[_PASSAGE] for row in out), default=0.0) or 1.0
        for row in out:  # the best line of all candidates counts 1
            row[_PASSAGE] /= best_passage
        return out


class Reranker:
    """Scores candidates with the trained networks (or one logistic model)."""

    def __init__(self, weights: dict[str, Any]):
        self.names = list(weights["features"])
        if self.names != list(FEATURES):
            raise ValueError("the weights belong to other features than this reader computes")
        self.mean = [float(x) for x in weights["mean"]]
        self.scale = [float(x) or 1.0 for x in weights["scale"]]
        n = len(FEATURES)
        if "nets" in weights:
            self.nets = []
            for net in weights["nets"]:
                w1 = [[float(v) for v in row] for row in net["w1"]]  # features x hidden
                b1 = [float(v) for v in net["b1"]]
                w2 = [float(v) for v in net["w2"]]
                if len(w1) != n or any(len(row) != len(b1) for row in w1) or len(w2) != len(b1):
                    raise ValueError("the weights of a network do not fit together")
                # hidden x features: one row per hidden unit, faster in plain Python
                self.nets.append(([list(col) for col in zip(*w1)], b1, w2))
            if not self.nets:
                raise ValueError("no network in the weights")
        else:  # one logistic model
            w = [float(x) for x in weights["weights"]]
            if len(w) != n:
                raise ValueError("the weights do not fit the features")
            self.nets = [([w], [float(weights["bias"])], [1.0])]
            self.linear = True

    @classmethod
    def load(cls, path: Path = WEIGHTS) -> "Reranker | None":
        try:
            return cls(json.loads(path.read_text(encoding="utf-8")))
        except (OSError, ValueError, KeyError, TypeError):
            return None

    def score(self, rows: list[list[float]]) -> list[float]:
        linear = getattr(self, "linear", False)
        out = []
        for row in rows:
            z = [(x - m) / s for x, m, s in zip(row, self.mean, self.scale)]
            total = 0.0
            for units, b1, w2 in self.nets:
                for wu, bu, ou in zip(units, b1, w2):
                    a = bu + sum(w * x for w, x in zip(wu, z))
                    total += ou * (a if linear or a > 0 else 0.0)
            out.append(total / len(self.nets))
        return out

    def rerank(self, features: Features, question: str, candidates: list[Any], keep: int = 20) -> list[Any]:
        head = candidates[:keep]
        scores = self.score(features.of(question, head))
        order = sorted(range(len(head)), key=lambda i: (-scores[i], i))
        return [head[i] for i in order] + candidates[keep:]
