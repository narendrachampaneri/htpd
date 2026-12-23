"""For rule questions of the training manual whose line_cover/table_line of the right section fell: show the best line in A and in B."""
import sys
from pathlib import Path
import numpy as np
W = Path("/tmp/htpd-work/wt/reader")
sys.path[:0] = [str(W / "reader"), str(W)]
from htpd_reader import open_bundle
from htpd_reader.answer import pieces
from htpd_reader.rerank import FEATURES, Features
from htpd_reader.retriever import Retriever, Settings
from htpd_reader.tokens import STOPWORDS
from model.questions import rule_questions
R = Path("/tmp/htpd-work/reader-work")
A, B = sys.argv[1:3]; N = int(sys.argv[3]) if len(sys.argv) > 3 else 12
ba, bb = open_bundle(R / A / "riscv-isa.htpd"), open_bundle(R / B / "riscv-isa.htpd")
ra, rb = Retriever(ba, Settings(rerank=False)), Retriever(bb, Settings(rerank=False))
def best(r, node, q):
    idf = r.word_index.idf; top = max(idf.values())
    ws = {t: idf.get(t, top) for t in dict.fromkeys(r.tokens(q)) if t not in STOPWORDS}; tot = sum(ws.values())
    out = (0, None)
    for ln in pieces(node):
        w = set(r.tokens(ln.text)) | (set(r.tokens(ln.header)) if ln.header else set())
        c = sum(v for t, v in ws.items() if t in w) / tot
        if c > out[0]: out = (c, ln)
    return out
seen = set(); n = 0
for q in rule_questions(ba):
    if q.source != "table": continue
    ca, la = best(ra, ba.nodes[q.gold], q.question); cb, lb = best(rb, bb.nodes[q.gold], q.question)
    if cb < ca - 1e-6 or (la and lb and la.kind == "row" and lb.kind != "row"):
        if q.gold in seen: continue
        seen.add(q.gold); n += 1
        if n > N: continue
        print(f"\nQ {q.question}   [{q.gold}]")
        for lab, c, ln in ((A, ca, la), (B, cb, lb)):
            if ln: print(f"   {lab}: {c:.2f} {ln.kind:8} head={ (ln.header or '')[:150]!r}\n        text={ln.text[:200]!r}")
print(n, "sections")
