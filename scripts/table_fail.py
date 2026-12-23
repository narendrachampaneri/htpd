"""List tables by cell recall with the best-matching output rows, to classify failures by hand."""
import sys, os, collections, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pathlib import Path
from pmc_truth import truth, cellkey
from md_blocks import from_htpd
D = sys.argv[1]; lo, hi, n = float(sys.argv[2]), float(sys.argv[3]), int(sys.argv[4]); show = len(sys.argv) > 5
res = []
for d in sorted(os.listdir(D)):
    if json.load(open(f"{D}/{d}/a.json")).get("is_historical_ocr"): continue
    T = truth(f"{D}/{d}/a.xml"); 
    if not T["tables"]: continue
    B = from_htpd(Path(f"{D}/{d}/fast.htpd"))
    rows = [(r, [cellkey(x) for x in r], b[2]) for b in B if b[0] == "t" for r in b[1]]
    alltext = cellkey(" ".join(" ".join(" ".join(r) for r in b[1]) if b[0] == "t" else b[1] if b[0] == "p" else b[2] for b in B))
    for ti, t in enumerate(T["tables"]):
        tm = tn = 0; pr = []; intext = 0
        for tr in t["rows"]:
            ne = [cellkey(x) for x in tr if cellkey(x)]
            if len(ne) < 2: continue
            best, bi = 0, None
            for i, (raw, r, pg) in enumerate(rows):
                m = sum((collections.Counter(ne) & collections.Counter(x for x in r if x)).values())
                if m > best: best, bi = m, i
            tm += best; tn += len(ne); intext += sum(x in alltext for x in ne); pr.append((best, len(ne), tr, rows[bi][0] if bi is not None else None))
        if tn: res.append((tm / tn, intext / tn, tn, d, t["label"], ti, pr))
res.sort(key=lambda x: x[0])
sel = [r for r in res if lo <= r[0] < hi]
print(len(res), "tables;", len(sel), f"with cell recall in [{lo},{hi});  cells in them {sum(r[2] for r in sel)} of {sum(r[2] for r in res)}")
print("of those, tables whose cell texts are mostly (>=80%) present somewhere in the output:", sum(r[1] >= .8 for r in sel))
import random; random.seed(5); pick = sel if len(sel) <= n else random.sample(sel, n)
for r in pick:
    print(f"\n## {r[3]} {r[4]} cells={r[2]} recall={r[0]:.2f} text-present={r[1]:.2f}")
    if show:
        for b, k, tr, o in [p for p in r[6] if p[0] < p[1]][:4]:
            print(f"   want {b}/{k}: {' | '.join(x[:26] for x in tr)[:190]}\n   got      : {' | '.join(x[:26] for x in o)[:190] if o else None}")
