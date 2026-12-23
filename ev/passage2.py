"""Throwaway measurement: score passages (lines, rows, titles) as well as whole sections. Settings are looked at on TUNE only.
usage: passage2.py SPLIT w1 w2 ..."""
import sys
sys.path[:0] = ["/home/user/htpd/reader", "/home/user/htpd"]
from pathlib import Path
import eval.systems_htpd
from eval import harness
from eval.questions import load
from htpd_reader import open_bundle
from htpd_reader.ask import Asker
from htpd_reader.bm25 import BM25
from htpd_reader.retriever import Settings
from htpd_reader.tokens import technical_tokens
from htpd_reader.answer import pieces
split = sys.argv[1]; W = [float(x) for x in sys.argv[2:]]
E = Path("/home/user/htpd/eval"); docs = harness.doc_splits()
Q = [q for q in load(sorted((E/"questions").glob("*.jsonl"))) if harness.split_of(q, docs) == split and q.kind != 4]
B = {}
def build(name):
    b = open_bundle(E/"bundles"/f"{name}.htpd"); ps = []; toks = []
    for i, n in enumerate(b.sections):
        tt = technical_tokens(n.title); toks.append(tt * 2); ps.append((i, n.page_start))
        for l in pieces(n):
            toks.append(tt + technical_tokens(l.text) + (technical_tokens(l.header) if l.header else [])); ps.append((i, l.page))
    return Asker(b, Settings(not_found_below=.17)), b.sections, ps, BM25(toks, k1=1.2, b=0.4)
rows = []
for q in Q:
    if q.bundle not in B: B[q.bundle] = build(q.bundle)
    a, sec, ps, ix = B[q.bundle]; r = a.ask(q.question); best = {}
    for p, v in ix.scores(technical_tokens(q.question)).items():
        i = ps[p][0]
        if v > best.get(i, (0, 0))[0]: best[i] = (v, p)
    order = sorted(best, key=lambda i: -best[i][0])[:50]
    rows.append((q, r, {n.id: k for k, n in enumerate(r.ranked, 1)}, {sec[i].id: k for k, i in enumerate(order, 1)}, {sec[i].id: ps[best[i][1]][1] for i in order}))
for w in W:
    c1 = c5 = c10 = pg = 0
    for q, r, br, pr, bp in rows:
        f = {x: 1/(10+br.get(x, 60)) + w/(10+pr.get(x, 60)) for x in {*br, *pr}}; rk = sorted(f, key=lambda x: -f[x]) if not r.not_found else list(br)
        page = (bp.get(rk[0], r.top_page) if w > 0 or w == -1 else r.top_page) if rk else None
        k = next((i for i, x in enumerate(rk, 1) if x in q.gold_sections), 99); c1 += k == 1; c5 += k <= 5; c10 += k <= 10; pg += page in q.gold_pages and not r.not_found
    n = len(rows); print(f"{split} w={w}: R@1 {c1/n:.3f} R@5 {c5/n:.3f} R@10 {c10/n:.3f} page {pg/n:.3f} (n={n})")
