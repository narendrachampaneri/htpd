"""score.py NAME IDLIST DIR : the numbers of tests/bench/articles.py for the outputs out/NAME/<id>.htpd; writes out/NAME.json (per article)."""
import sys, json, collections, pickle, os
W = "/tmp/htpd-work/wt/tables"
sys.path.insert(0, W + "/tests/bench")
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
import run_bench as rb, articles as ar
T0 = Path("/tmp/htpd-work/tables-work")
def truth_of(d):
    cache = T0 / "truth" / (d.name + ".pkl"); cache.parent.mkdir(exist_ok=True)
    if cache.exists(): return pickle.loads(cache.read_bytes())
    t = ar.truth((d / "a.xml").read_bytes()); cache.write_bytes(pickle.dumps(t)); return t
def table_scores(truth, h):
    """per table (cells, found) with the same rule as articles.score"""
    rows = [collections.Counter(filter(None, map(ar.cell_key, ar.split_row(line)))) for block in h.table_blocks for _p, line in block]
    rows_with = collections.defaultdict(set)
    for r, row in enumerate(rows):
        for cell in row: rows_with[cell].add(r)
    used = set(); out = []
    for table in truth["tables"]:
        cells = found = 0
        for row in table:
            wanted = collections.Counter(filter(None, map(ar.cell_key, row)))
            if wanted.total() < 2: continue
            cells += wanted.total()
            shared = {r: (wanted & rows[r]).total() for cell in wanted for r in rows_with.get(cell, ()) if r not in used}
            if shared:
                best = max(shared, key=lambda r: (shared[r], -r)); used.add(best); found += shared[best]
        out.append((cells, found))
    return out
def one(job):
    name, i, root = job
    d = Path(root) / i; f = T0 / "out" / name / (i + ".htpd")
    if not f.exists(): return i, None
    if json.loads((d / "a.json").read_text()).get("is_historical_ocr"): return i, None
    T = truth_of(d)
    if not T["paragraphs"]: return i, None
    h = rb.parse_htpd(f); s = ar.score(T, h, rb.tokens)[0]; s["tables_each"] = table_scores(T, h); s["bytes"] = f.stat().st_size
    s["rows_file"] = sum(len(b) for b in h.table_blocks)
    return i, s
def total(R):
    t = collections.Counter()
    for s in R.values():
        for k, v in s.items():
            if k != "tables_each": t[k] += v
    return t
def show(name, R):
    t = total(R)
    print(f"{name:14}{len(R):4} articles | cells {t['art_cells_ok']/t['art_cells']:.4f} ({t['art_cells_ok']} of {t['art_cells']}) | tables {t['art_tables_ok']/t['art_tables']:.4f} ({t['art_tables_ok']} of {t['art_tables']}) | headings {t['art_heads_ok']/t['art_heads']:.4f} false {t['art_heads_false']} | paragraphs {t['art_paras_ok']/t['art_paras']:.4f} | signs {t['art_signs_ok']/max(1,t['art_signs']):.4f} | rows in file {t['rows_file']} | bytes {t['bytes']}")
if __name__ == "__main__":
    name, lst, root = sys.argv[1:4]
    ids = open(lst).read().split()
    with ProcessPoolExecutor(2) as ex: R = {i: s for i, s in ex.map(one, [(name, i, root) for i in ids], chunksize=4) if s}
    json.dump(R, open(T0 / "out" / (name + ".json"), "w")); show(name, R)
