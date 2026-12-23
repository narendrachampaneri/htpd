"""Print sections of a training document to read before writing questions.
show.py NAME N [skip]   an even spread of N sections with 25+ words (every section once, long ones shortened)
show.py NAME =12,15     these sections in full"""
import hashlib, sys
from pathlib import Path
W = Path("/tmp/htpd-work/wt/reader")
sys.path[:0] = [str(W / "reader"), str(W)]
from htpd_reader import open_bundle
R = Path("/tmp/htpd-work/reader-work")
n = sys.argv[1]
p = R / "train" / f"{n}.htpd"
b = open_bundle(p if p.exists() else W / "eval/bundles" / f"{n}.htpd")
MAXW = int(sys.argv[3]) if len(sys.argv) > 3 else 170
def show(i, s, limit):
    print(f"\n#{i} {' > '.join(b.path_titles(s)[1:])[-110:]}")
    left = limit
    for blk in s.blocks:
        if blk.kind == "figure": continue
        w = blk.text.split(" ")
        if left <= 0: print("  ..."); break
        t = " ".join(w[:left]); left -= len(w)
        print(f"  p{blk.page} {'T ' if blk.kind == 'table' else 'C ' if blk.kind == 'code' else ''}" + t.replace("\n", "\n     "))
if sys.argv[2].startswith("="):
    for i in map(int, sys.argv[2][1:].split(",")): show(i, b.sections[i - 1], 100000)
else:
    SKIP = ("contents", "index", "revision", "license", "copyright", "preface", "contributors", "bibliography", "references", "list of", "change", "acknowledg", "legal")
    ok = [(i, s) for i, s in enumerate(b.sections, 1) if len(s.text.split()) >= 25 and not any(k in s.title.lower() for k in SKIP) and s.heading_from not in ("none", "pages")]
    N = min(int(sys.argv[2]), len(ok)); step = len(ok) / N
    for k in range(N):
        i, s = ok[int(k * step)]; show(i, s, MAXW)
