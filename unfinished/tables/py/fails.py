"""fails.py NAME IDLIST DIR : for every table of the truth: cells, found, how many of the cells' texts are somewhere in the file, and where; writes out/NAME.fails.json"""
import sys, json, collections, re
from score import T0, truth_of, rb, ar
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
def one(job):
    name, i, root = job; d = Path(root) / i; f = T0 / "out" / name / (i + ".htpd")
    if not f.exists() or json.loads((d / "a.json").read_text()).get("is_historical_ocr"): return []
    T = truth_of(d)
    if not T["paragraphs"]: return []
    h = rb.parse_htpd(f)
    lines = [(p, line, b) for b, block in enumerate(h.table_blocks) for p, line in block]
    rows = [collections.Counter(filter(None, map(ar.cell_key, ar.split_row(line)))) for _p, line, _b in lines]
    rows_with = collections.defaultdict(set)
    for r, row in enumerate(rows):
        for cell in row: rows_with[cell].add(r)
    whole = ar.cell_key(" ".join(line for _k, ls in h.units for _p, line in ls))
    used = set(); out = []
    for k, table in enumerate(T["tables"]):
        cells = found = present = 0; detail = []; pages = collections.Counter()
        for row in table:
            wanted = collections.Counter(filter(None, map(ar.cell_key, row)))
            if wanted.total() < 2: detail.append((0, 0, row, None, None)); continue
            cells += wanted.total(); present += sum(n for c, n in wanted.items() if c in whole)
            shared = {r: (wanted & rows[r]).total() for cell in wanted for r in rows_with.get(cell, ()) if r not in used}
            got = None; pg = None; n = 0
            if shared:
                best = max(shared, key=lambda r: (shared[r], -r)); used.add(best); n = shared[best]; found += n; got = lines[best][1]; pg = lines[best][0]
                if n >= 2: pages[pg] += 1
            detail.append((n, wanted.total(), row, got, pg))
        out.append(dict(id=i, table=k, cells=cells, found=found, present=present, page=pages.most_common(1)[0][0] if pages else None, detail=detail, rows=len(table), cols=max(map(len, table), default=0)))
    return out
if __name__ == "__main__":
    name, lst, root = sys.argv[1:4]
    with ProcessPoolExecutor(2) as ex: R = [t for r in ex.map(one, [(name, i, root) for i in open(lst).read().split()], chunksize=4) for t in r]
    json.dump(R, open(T0 / "out" / (name + ".fails.json"), "w"))
    R = [t for t in R if t["cells"]]
    lost = sum(t["cells"] - t["found"] for t in R)
    print(len(R), "tables, cells", sum(t["cells"] for t in R), "lost", lost, "of those not even as text in the file:", sum(t["cells"] - t["present"] for t in R))
    for lo, hi in ((0, .1), (.1, .3), (.3, .5), (.5, .7), (.7, .9), (.9, 1), (1, 1.1)):
        s = [t for t in R if lo <= t["found"] / t["cells"] < hi]
        print(f"  recall {lo:.1f}-{hi:.1f}: {len(s):4} tables, {sum(t['cells'] for t in s):6} cells, lost {sum(t['cells'] - t['found'] for t in s):5}, text present {sum(t['present'] for t in s)}")
