"""Many features at once, for the experiments. The first 14 are the ones of the shipped re-ranker."""
from common import *
import math, re
from collections import Counter
from htpd_reader.answer import _SENTENCE_END, pieces
from htpd_reader.bm25 import BM25
from htpd_reader.rerank import FEATURES, Features
from htpd_reader.retriever import Retriever, Settings, _SECTION_REF, specific_terms, Candidate, RRF_K
from htpd_reader.tokens import STOPWORDS, technical_tokens as T
from stems import light

MARK = re.compile(r"\s*\[(?:>+|=+|>+=+)\]")
def span(cell):
    """(text without marks, extra columns, extra rows)"""
    m = re.search(r"\s*(?:\[(>+)\])?\s*(?:\[(=+)\])?$", cell)
    if not m or not (m.group(1) or m.group(2)): return cell, 0, 0
    return cell[:m.start()], len(m.group(1) or ""), len(m.group(2) or "")

def table_lines(text):
    """[(row text, words that stand over or beside it by merged cells, header text, is header)] of a table block"""
    rows = [r for r in text.split("\n") if not re.match(r"^<!-- page \d+ -->$", r)]
    cells = [r.split(" | ") for r in rows]
    extra = [[] for _ in rows]
    for i, row in enumerate(cells):
        for j, c in enumerate(row):
            t, dx, dy = span(c)
            for k in range(1, dy + 1):
                if i + k < len(rows) and t: extra[i + k].append(t)
    h = 1
    if rows:
        h = 1 + max((span(c)[2] for c in cells[0]), default=0)
        if h >= len(rows): h = 1
    header = "\n".join(rows[:h])
    return [(r, " ".join(extra[i]), header if i >= h else None, i < h) for i, r in enumerate(rows) if r.strip()]

NEW = ("words_ns_rank", "stem_rank", "stem_bm25", "stem_text", "sent_s", "row_s", "best_s", "split_s", "passage", "title_s", "title_in_q",
       "path_s", "cell_match", "pairs_s", "window", "best_rel", "leaf", "first_line", "colon")
NAMES = tuple(FEATURES) + NEW

class Lab:
    def __init__(self, b):
        self.b = b; self.r = r = Retriever(b, Settings(rerank=False)); self.f = Features(r); self.S = r.sections
        toks = [(T(s.title), T(s.text)) for s in self.S]
        self.stem = {}
        st = self.st
        self.six = BM25([st(t) * 2 + st(x) for t, x in toks])
        self.cache = {}
    def st(self, ts):
        out = []
        for t in ts:
            s = self.stem.get(t)
            if s is None: s = self.stem[t] = light(t)
            out.append(s)
        return out
    def stage1(self, question, k=50, stems=1.0, tree=0.01, ns=True):
        r = self.r; q = T(question); nq = [t for t in q if t not in STOPWORDS] or q
        lists = {"words": [i for i, _ in r.word_index.top(nq if ns else q, 50)], "tree": [i for i, _ in r.tree_index.top(nq if ns else q, 50)]}
        if stems: lists["stems"] = [i for i, _ in self.six.top(self.st(nq), 50)]
        fused, ranks = {}, {}
        for name, order in lists.items():
            w = {"tree": tree, "stems": stems}.get(name, 1.0)
            for n, i in enumerate(order, 1):
                fused[i] = fused.get(i, 0.0) + w / (RRF_K + n); ranks.setdefault(i, {})[name] = n
        for m in _SECTION_REF.finditer(question):
            i = r.by_number.get(m.group(1).lower())
            if i is not None: fused[i] = fused.get(i, 0.0) + 1.0; ranks.setdefault(i, {})["number"] = 1
        order = sorted(fused, key=lambda i: (-fused[i], i))[:k]
        return [Candidate(self.S[i], fused[i], ranks.get(i, {})) for i in order]
    def node(self, n):
        g = self.cache.get(n.id)
        if g: return g
        st = self.st
        seq = st(T(n.title) + T(n.text)); lines = []; cells = []
        for b in n.blocks:
            if b.kind == "table":
                for text, ext, head, is_h in table_lines(b.text):
                    own = st(T(text)); ctx = set(st(T(ext))) | (set(st(T(head))) if head else set())
                    parts = [frozenset(st(T(c))) for c in text.split(" | ")]
                    cells += [p for p in parts if 0 < len(p) <= 6]
                    split = None
                    if len(own) > 40:
                        cs = text.split(" | "); short = set(); long = []
                        for c, p in zip(cs, parts):
                            if len(c.split()) <= 12: short |= p
                            else: long += [set(st(T(x))) for x in _SENTENCE_END.split(c)]
                        split = [short | x | ctx for x in long] or None
                    lines.append((set(own) | ctx, "row", len(own), split))
            elif b.kind == "figure":
                own = st(T(b.text)); lines.append((set(own), "sentence", len(own), None))
            else:
                parts = b.text.split("\n") if b.kind == "code" or " | " in b.text else _SENTENCE_END.split(b.text)
                kind = "code" if b.kind == "code" else "row" if " | " in b.text else "sentence"
                for x in parts:
                    if x.strip():
                        own = st(T(x)); lines.append((set(own), kind, len(own), None))
        titles = self.b.path_titles(n)[1:]
        g = self.cache[n.id] = (set(seq), seq, lines, cells, st(T(n.title)), set(st(T(" ".join(titles)))))
        return g
    def of(self, question, cands):
        """rows of all features"""
        r = self.r; base = self.f.of(question, cands)
        q = T(question); nq = list(dict.fromkeys(t for t in q if t not in STOPWORDS)) or q
        sq = list(dict.fromkeys(self.st(nq))); idf = self.six.idf; top = max(idf.values(), default=1.0)
        W_ = {t: idf.get(t, top) for t in sq}; total = sum(W_.values()) or 1.0
        s_bm = self.six.scores(sq); best_bm = max((s_bm.get(self.f.index[c.node.id], 0.0) for c in cands), default=0) or 1.0
        qseq = self.st([t for t in q if t not in STOPWORDS]); pairs = set(zip(qseq, qseq[1:]))
        cov = lambda ws: sum(w for t, w in W_.items() if t in ws) / total
        rows = []
        for c, bf in zip(cands, base):
            words, seq, lines, cells, title, path = self.node(c.node)
            sent = row = split = passage = first = 0.0
            for n, (ws, kind, ln, sp) in enumerate(lines):
                x = cov(ws)
                if kind == "row":
                    row = max(row, x); y = max(cov(s) for s in sp) if sp else x
                else:
                    sent = max(sent, x); y = x
                split = max(split, y)
                if n < 2: first = max(first, x)
                if x: passage = max(passage, x * total * 2.2 / (1 + 1.2 * (0.25 + 0.75 * ln / 25.0)))
            cm = max((cov(p) for p in cells if all(t in W_ for t in p)), default=0.0)
            pos = [(i, t) for i, t in enumerate(seq) if t in W_]
            best_w = 0.0; j = 0; cnt = Counter(); cur = 0.0
            for i, (p, t) in enumerate(pos):  # a window of 40 words
                cnt[t] += 1
                if cnt[t] == 1: cur += W_[t]
                while pos[j][0] < p - 40:
                    cnt[pos[j][1]] -= 1
                    if cnt[pos[j][1]] == 0: cur -= W_[pos[j][1]]
                    j += 1
                best_w = max(best_w, cur)
            tw = {t: idf.get(t, top) for t in title if t not in STOPWORDS and not t.replace(".", "").isdigit()}
            spairs = set(zip(seq, seq[1:])) if pairs else set()
            rows.append(list(bf) + [
                1.0 / c.ranks["words"] if "words" in c.ranks else 0.0, 1.0 / c.ranks["stems"] if "stems" in c.ranks else 0.0,
                s_bm.get(self.f.index[c.node.id], 0.0) / best_bm, cov(words), sent, row, max(sent, row), split, passage, cov(set(title)),
                (sum(w for t, w in tw.items() if t in W_) / sum(tw.values())) if tw else 0.0, cov(path), cm,
                len(pairs & spairs) / len(pairs) if pairs else 0.0, best_w / total, 0.0, 0.0 if c.node.children else 1.0, first,
                1.0 if c.node.blocks else 0.0])
        i_p, i_b, i_r = NAMES.index("passage"), NAMES.index("best_s"), NAMES.index("best_rel")
        mp = max((x[i_p] for x in rows), default=0) or 1.0; mb = max((x[i_b] for x in rows), default=0) or 1.0
        for x in rows: x[i_p] /= mp; x[i_r] = x[i_b] / mb
        return rows
