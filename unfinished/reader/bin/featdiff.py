"""The same questions on the same document from two converters: how do the features of the right section change?
Only the tuning questions and rule questions of the training manual are used."""
import sys
from pathlib import Path
import numpy as np
W = Path("/tmp/htpd-work/wt/reader")
sys.path[:0] = [str(W / "reader"), str(W)]
from htpd_reader import open_bundle
from htpd_reader.rerank import FEATURES, Features, Reranker
from htpd_reader.retriever import Retriever, Settings
from eval.questions import load
from model.questions import rule_questions
R = Path("/tmp/htpd-work/reader-work")
A, B = sys.argv[1:3]
def setup(v, n):
    b = open_bundle(R / v / f"{n}.htpd"); r = Retriever(b, Settings(rerank=False)); return b, r, Features(r)
rr = Reranker.load()
def run(name, qs):
    (ba, ra, fa), (bb, rb, fb) = setup(A, name), setup(B, name)
    res = {"n": 0}
    dF = []; hitsA = []; hitsB = []; moved = []
    for q, golds, src in qs:
        out = []
        for r, f in ((ra, fa), (rb, fb)):
            c = r.retrieve(q, k=20).candidates
            x = np.array(f.of(q, c)); s = np.array(rr.score(x.tolist())); order = np.argsort(-s, kind="stable")
            pos = [i for i, k in enumerate(order) if c[k].node.id in golds]
            wpos = [i for i, k in enumerate(c) if k.node.id in golds]
            gi = next((i for i, k in enumerate(c) if k.node.id in golds), None)
            out.append((pos[0] + 1 if pos else None, wpos[0] + 1 if wpos else None, x[gi] if gi is not None else None, s))
        (pa, wa, xa, _), (pb, wb, xb, _) = out
        hitsA.append((pa, wa)); hitsB.append((pb, wb))
        if xa is not None and xb is not None:
            dF.append(xb - xa)
        if pa != pb: moved.append((src, q, pa, pb))
    def rec(h, j, k): return np.mean([1.0 if x[j] and x[j] <= k else 0.0 for x in h])
    print(f"== {name}: {len(qs)} questions")
    for lab, h in ((A, hitsA), (B, hitsB)):
        print(f"  {lab:6} words R@1 {rec(h,1,1):.3f} R@5 {rec(h,1,5):.3f}   rerank R@1 {rec(h,0,1):.3f} R@5 {rec(h,0,5):.3f}")
    d = np.array(dF)
    print("  change of the right section's features (mean, share changed, mean |change| where changed)")
    for i, f in enumerate(FEATURES):
        ch = np.abs(d[:, i]) > 1e-9
        print(f"    {f:13} {d[:,i].mean():+.4f}  {ch.mean():.3f}  {np.abs(d[ch,i]).mean() if ch.any() else 0:.3f}")
    print("  re-ranked place changed:", len(moved), "better", sum(1 for m in moved if (m[3] or 99) < (m[2] or 99)), "worse", sum(1 for m in moved if (m[3] or 99) > (m[2] or 99)))
    return moved
for n in ("aaelf64", "riscv-priv"):
    qs = [(q.question, set(q.gold_sections), f"kind{q.kind}") for q in load([W / f"eval/questions/{n}.jsonl"]) if q.kind != 4]
    m = run(n, qs)
    for x in m: print("     ", x)
b = open_bundle(R / A / "riscv-isa.htpd")
for src in ("table", "term", "title"):
    qs = [(q.question, {q.gold}, q.source) for q in rule_questions(b) if q.source == src]
    print("rule questions of kind", src, "made from the file of", A)
    m = run("riscv-isa", qs)
    for x in m[:12]: print("     ", x)
