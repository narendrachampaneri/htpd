"""false_rows.py OLD NEW: rows with 3 cells or more in the file of which less than half the cells stand in one row of a table of the publisher."""
import sys, collections
sys.path.insert(0, "/home/user/htpd/tests/bench")
import articles as ar
import run_bench as rb
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
D = Path("/tmp/htpd-work/data"); test = {l.split()[0] for l in open("/home/user/htpd/tests/bench/articles.list") if " test " in l}
def one(d):
    if not (d / sys.argv[2]).exists() or not (d / "a.xml").exists(): return None
    T = ar.truth((d / "a.xml").read_bytes())
    if not T["paragraphs"]: return None
    truth = [collections.Counter(filter(None, map(ar.cell_key, r))) for t in T["tables"] for r in t]; where = collections.defaultdict(set)
    for i, r in enumerate(truth):
        for c in r: where[c].add(i)
    out = []
    for fn in sys.argv[1:3]:
        bad = []
        for b in rb.parse_htpd(d / fn).table_blocks:
            for _p, line in b:
                c = collections.Counter(filter(None, map(ar.cell_key, ar.split_row(line))))
                if c.total() < 3: continue
                best = max(((c & truth[i]).total() for i in {i for x in c for i in where.get(x, ())}), default=0)
                if 2 * best < c.total(): bad.append(line)
        out.append(bad)
    return d.parent.name + "/" + d.name, *out
if __name__ == "__main__":
    J = [d for s in ("pmc", "pmctrain") for d in sorted((D / s).iterdir()) if d.is_dir()]
    with ProcessPoolExecutor(4) as ex: R = [r for r in ex.map(one, J, chunksize=8) if r]
    print("rows that are in no table of the publisher:", sum(len(r[1]) for r in R), "->", sum(len(r[2]) for r in R), "| more in", sum(len(r[2]) > len(r[1]) for r in R), "articles, less in", sum(len(r[2]) < len(r[1]) for r in R))
    for n, a, b in sorted(R, key=lambda r: len(r[1]) - len(r[2]))[:14]:
        t = n.split("/")[1] in test; new = [x for x in b if x not in set(a)]; print("TEST" if t else n, len(a), "->", len(b), "" if t else "\n     " + "\n     ".join(x[:170] for x in new[1:4]))
