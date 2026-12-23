"""Throwaway measurement: does scoring passages (blocks/lines) instead of whole sections fix the reader's misses?
Chosen on TUNE only; TEST is printed once for the final setting. No project file is changed."""
import sys, json, math, collections
sys.path[:0] = ["/home/user/htpd/reader", "/home/user/htpd"]
from pathlib import Path
import eval.systems_htpd
from eval import harness
from eval.questions import load, norm
from htpd_reader import open_bundle
from htpd_reader.ask import Asker
from htpd_reader.bm25 import BM25
from htpd_reader.retriever import Settings
from htpd_reader.tokens import technical_tokens, STOPWORDS
from htpd_reader.answer import pieces
E = Path("/home/user/htpd/eval"); docs = harness.doc_splits()
Q = load(sorted((E/"questions").glob("*.jsonl")))
class P:
    def __init__(s, name):
        s.b = open_bundle(E/"bundles"/f"{name}.htpd"); s.a = Asker(s.b, Settings(not_found_below=.17)); s.sec = s.b.sections
        s.ps = []; toks = []
        for i, n in enumerate(s.sec):
            tt = technical_tokens(n.title)
            toks.append(tt * 2); s.ps.append((i, n.page_start, n.title))
            for l in pieces(n):
                toks.append(tt + technical_tokens(l.text) + (technical_tokens(l.header) if l.header else [])); s.ps.append((i, l.page, l.text))
        s.ix = BM25(toks, k1=1.2, b=0.4)
    def ask(s, q, w):
        r = s.a.ask(q); base = [n.id for n in r.ranked]
        if r.not_found or w == 0: return base, r.top_page, r
        sc = s.ix.scores(technical_tokens(q)); best = {}
        for p, v in sc.items():
            i = s.ps[p][0]
            if v > best.get(i, (0, 0))[0]: best[i] = (v, p)
        order = sorted(best, key=lambda i: -best[i][0])[:50]; pr = {s.sec[i].id: k for k, i in enumerate(order, 1)}; bp = {s.sec[i].id: s.ps[best[i][1]][1] for i in order}
        br = {x: k for k, x in enumerate(base, 1)}
        f = {x: 1/(10+br.get(x, 60)) + w/(10+pr.get(x, 60)) for x in {*br, *pr}}
        rk = sorted(f, key=lambda x: -f[x]); return rk, bp.get(rk[0], r.top_page), r
cache = {}
def run(split, w):
    n = c1 = c5 = pg = 0
    for q in Q:
        if harness.split_of(q, docs) != split or q.kind == 4: continue
        p = cache.setdefault(q.bundle, P(q.bundle)) if q.bundle in cache else cache.setdefault(q.bundle, P(q.bundle))
        rk, page, r = p.ask(q.question, w); n += 1
        k = next((i for i, x in enumerate(rk, 1) if x in q.gold_sections), 99); c1 += k == 1; c5 += k <= 5; pg += page in q.gold_pages and not r.not_found
    return f"{split} w={w}: R@1 {c1/n:.3f} R@5 {c5/n:.3f} page {pg/n:.3f} (n={n})"
for w in (0, .25, .5, 1.0, 2.0): print(run("tune", w))
