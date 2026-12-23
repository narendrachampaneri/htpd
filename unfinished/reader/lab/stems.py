"""Does word search over stems find more? Training documents (my questions) and the tuning split, never a test document."""
from common import *
import re
from collections import Counter
from htpd_reader import open_bundle
from htpd_reader.bm25 import BM25
from htpd_reader.retriever import Retriever, Settings, stem
from htpd_reader.tokens import technical_tokens, STOPWORDS
from eval.questions import load
_W = re.compile(r"^[a-z]+$")
def light(w):
    """plural, -ing, -ed, -ly, final e, doubled letter"""
    if not _W.match(w) or len(w) < 4: return w
    if w.endswith("sses"): w = w[:-2]
    elif w.endswith("ies") and len(w) > 4: w = w[:-3] + "y"
    elif w.endswith("s") and not w.endswith(("ss", "us", "is")): w = w[:-1]
    for suf in ("ing", "ed"):
        if w.endswith(suf) and len(w) - len(suf) >= 3 and re.search("[aeiouy]", w[:-len(suf)]):
            w = w[:-len(suf)]
            if len(w) > 3 and w[-1] == w[-2] and w[-1] not in "lsz": w = w[:-1]
            break
    if w.endswith("ly") and len(w) > 5: w = w[:-2]
    if w.endswith("e") and len(w) >= 4: w = w[:-1]
    if w.endswith("y") and len(w) >= 4: w = w[:-1] + "i"
    return w
def st1(ts): return [light(t) for t in ts]
def st0(ts): return [stem(t) if _W.match(t) and len(t) > 3 else t for t in ts]
def pos(ids, gold): return next((i for i, s in enumerate(ids, 1) if s in gold), None)
def rrf(lists, ws, k=60):
    f = {}
    for l, w in zip(lists, ws):
        for r, i in enumerate(l, 1): f[i] = f.get(i, 0) + w / (k + r)
    return sorted(f, key=lambda i: (-f[i], i))
if __name__ == "__main__":
    tot = {}
    def add(group, sys, p):
        c = tot.setdefault((group, sys), Counter()); c["n"] += 1; c["mrr"] += 1 / p if p else 0
        for k in (1, 5, 10, 20, 30, 50): c[k] += bool(p and p <= k)
    for name in TRAIN + TUNE:
        b = open_bundle(bundle_path(name)); r = Retriever(b, Settings(rerank=False)); S = r.sections; T = technical_tokens
        toks = [(T(s.title), T(s.text)) for s in S]
        ix0 = BM25([st0(t) * 2 + st0(x) for t, x in toks]); ix1 = BM25([st1(t) * 2 + st1(x) for t, x in toks])
        path = BM25([st1(T(" ".join(b.path_titles(s)[1:]))) for s in S])
        qs = [q for q in load([R / "q" / f"{name}.jsonl" if name in TRAIN else W / f"eval/questions/{name}.jsonl"]) if q.kind != 4]
        g = "mine" if name in TRAIN else "tune"
        ids = [s.id for s in S]
        for q in qs:
            w = [i for i, _ in r.word_index.top(T(q.question), 100)]
            s0 = [i for i, _ in ix0.top(st0(T(q.question)), 100)]; s1 = [i for i, _ in ix1.top(st1(T(q.question)), 100)]
            nq = [t for t in T(q.question) if t not in STOPWORDS]
            ns = [i for i, _ in r.word_index.top(nq, 100)]
            s1n = [i for i, _ in ix1.top(st1(nq), 100)]
            pt = [i for i, _ in path.top(st1(nq), 100)]
            for sysname, order in (("words", w), ("words no stopwords", ns), ("stem() of the reader", s0), ("light stems", s1), ("light stems, no stopwords", s1n),
                                   ("words + light stems", rrf([w, s1], [1, 1])), ("words + stems(no stop)", rrf([w, s1n], [1, 1])),
                                   ("stems(no stop) + 0.01 path", rrf([s1n, pt], [1, .01])), ("w + s + 0.2 path", rrf([w, s1n, pt], [1, 1, .2]))):
                add(g, sysname, pos([ids[i] for i in order], q.gold_sections))
    for (g, s), c in tot.items():
        n = c["n"]; print(f"{g:5} {s:28} n={n} @1 {c[1]/n:.3f} @5 {c[5]/n:.3f} @10 {c[10]/n:.3f} @20 {c[20]/n:.3f} @30 {c[30]/n:.3f} @50 {c[50]/n:.3f} MRR {c['mrr']/n:.3f}")
