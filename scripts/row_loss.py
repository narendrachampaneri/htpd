"""row_loss.py DOC OLD NEW: which rows of the publisher's tables are found less in NEW (learning articles only)."""
import sys, collections
sys.path.insert(0, "/home/user/htpd/tests/bench")
from pathlib import Path
import run_bench as rb, articles as ar
D = next(p for p in (Path("/tmp/htpd-work/data")/s/sys.argv[1] for s in ("pmctrain","pmc")) if p.exists()); assert not any(l.startswith(sys.argv[1]) and " test " in l for l in open("/home/user/htpd/tests/bench/articles.list")), "a test article"; T = ar.truth((D/"a.xml").read_bytes())
def rows_of(fn):
    h = rb.parse_htpd(D/fn); L=[line for b in h.table_blocks for _p, line in b]
    return L, [collections.Counter(filter(None, map(ar.cell_key, ar.split_row(l)))) for l in L]
def match(rows):
    used=set(); out=[]
    for ti, table in enumerate(T["tables"]):
        for row in table:
            w = collections.Counter(filter(None, map(ar.cell_key, row)))
            if w.total() < 2: continue
            sh = {r: (w & rows[r]).total() for r in range(len(rows)) if r not in used}; sh = {r: n for r, n in sh.items() if n}
            if sh: b = max(sh, key=lambda r: (sh[r], -r)); used.add(b); out.append((ti, row, w.total(), sh[b], b))
            else: out.append((ti, row, w.total(), 0, None))
    return out
(LA, A), (LB, B) = rows_of(sys.argv[2]), rows_of(sys.argv[3]); n = 0
for a, b in zip(match(A), match(B)):
    if b[3] < a[3] and n < 8:
        n += 1; print(f"table {a[0]}: {a[3]} -> {b[3]} of {a[2]}\n  truth {' | '.join(a[1])[:200]}\n  old   {LA[a[4]][:200]}\n  new   {(LB[b[4]] if b[4] is not None else '-')[:200]}")
