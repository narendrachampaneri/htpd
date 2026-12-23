"""new_score.py FILE [json]: the numbers of tests/bench/articles.py for one output of all articles, 4 at a time."""
import sys, json, collections, time
sys.path.insert(0, "/home/user/htpd/tests/bench"); sys.path.insert(0, "/tmp/htpd-work/score2")
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
import articles as ar, run_bench as rb; assert "score2" in ar.__file__
D = Path("/tmp/htpd-work/data")
def one(job):
    d, fn = job
    if json.loads((d/"a.json").read_text()).get("is_historical_ocr") or not (d/fn).exists(): return None
    T = ar.truth((d/"a.xml").read_bytes())
    if not T["paragraphs"]: return None
    t = time.perf_counter(); s = ar.score(T, rb.parse_htpd(d/fn), rb.tokens)[0]; return d.parent.name, d.name, s, time.perf_counter() - t
if __name__ == "__main__":
    fn = sys.argv[1]; test = {p.name for p in (D/"pmc").iterdir()}
    jobs = [(d, fn) for s in ("pmc", "pmctrain") for d in sorted((D/s).iterdir()) if s == "pmc" or d.name not in test]
    with ProcessPoolExecutor(4) as ex: R = [r for r in ex.map(one, jobs, chunksize=4) if r]
    for s in ("pmctrain", "pmc"):
        t = collections.Counter(); n = 0
        for a, b, c, _ in R:
            if a == s: t.update(c); n += 1
        print(f"{s:9} {n:3} articles: headings {t['art_heads_ok']/t['art_heads']:.3f} of {t['art_heads']}, false {t['art_heads_false']}; paragraphs {t['art_paras_ok']/t['art_paras']:.3f} of {t['art_paras']}; cells {t['art_cells_ok']/t['art_cells']:.3f} of {t['art_cells']}; tables {t['art_tables_ok']/t['art_tables']:.3f} of {t['art_tables']}")
    print("slowest:", sorted(((round(r[3], 2), r[1]) for r in R), reverse=True)[:3])
    if len(sys.argv) > 2: json.dump({f"{a}/{b}": c for a, b, c, _ in R}, open(sys.argv[2], "w"))
