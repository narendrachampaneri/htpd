"""text_as_table.py OLD NEW: blocks of table rows in NEW that look like columns of running text and are no rows in OLD."""
import sys, re, json
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
D = Path("/tmp/htpd-work/data"); test = {l.split()[0] for l in open("/home/user/htpd/tests/bench/articles.list") if " test " in l}
def blocks(p):
    out, now = [], None
    for l in p.read_text(encoding="utf-8", errors="replace").split("\n"):
        if l.startswith("```"):
            if now is None: now = [] if l == "```text" else False
            else:
                if now: out.append(now)
                now = None
        elif now is not None and now is not False: now.append(l)
    return out
def one(d):
    try: old = {r for b in blocks(d / sys.argv[1]) for r in b}; new = blocks(d / sys.argv[2])
    except OSError: return []
    got = []
    for b in new:
        rows = [r for r in b if not r.startswith("<!--")]
        # pairs of rows where a cell goes on in the next row: no mark at its end, a small letter at the next start
        go = 0
        for a, c in zip(rows, rows[1:]):
            A, C = a.split(" | "), c.split(" | ")
            go += len(A) == len(C) and sum(len(x.split()) >= 3 and len(y.split()) >= 3 and re.search(r"[a-z,-]$", x.strip()) is not None and re.match(r"[a-z]", y.strip()) is not None for x, y in zip(A, C)) >= 1
        if len(rows) >= 3 and go >= 2 and go >= 0.25 * len(rows) and sum(r not in old for r in rows) >= 0.5 * len(rows): got.append((go, len(rows), rows))
    return [(d.parent.name + "/" + d.name, *g) for g in got]
if __name__ == "__main__":
    J = [d for s in ("wild", "pmc", "pmctrain") for d in sorted((D / s).iterdir()) if d.is_dir()]
    with ProcessPoolExecutor(4) as ex: R = [r for x in ex.map(one, J, chunksize=8) for r in x]
    print(len(R), "blocks in", len({r[0] for r in R}), "documents")
    for name, go, n, rows in sorted(R, key=lambda r: -r[1] / r[2]):
        t = name.split("/")[1] in test
        print(f"{'TEST article' if t else name}  {go} of {n} rows go on in the next"); 
        if not t: print("\n".join("      " + r[:170] for r in rows[:4]))
