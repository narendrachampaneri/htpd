"""Share of the runs of 8 words of each candidate that also stand in a test or tuning manual."""
import re, sys
from pathlib import Path
W = Path("/tmp/htpd-work/wt/reader")
sys.path[:0] = [str(W / "reader"), str(W)]
from htpd_reader import open_bundle
R = Path("/tmp/htpd-work/reader-work")
WORD = re.compile(r"[a-z0-9_]+")
def runs(p, n=8):
    b = open_bundle(p); out = set(); 
    for s in b.sections:
        w = WORD.findall((s.title + " " + s.text).lower())
        out.update(tuple(w[i:i + n]) for i in range(len(w) - n + 1))
    return out
held = {n: runs(W / "eval/bundles" / f"{n}.htpd") for n in ("aapcs64", "riscv-debug", "aaelf64", "riscv-priv")}
print(f"{'':14}{'runs':>8}" + "".join(f"{n:>22}" for n in held))
paths = [W / "eval/bundles/riscv-isa.htpd"] + sorted((R / "train").glob("*.htpd"))
for p in paths:
    r = runs(p)
    print(f"{p.name.removesuffix('.htpd'):14}{len(r):8}" + "".join(f"{len(r & h):10} {100*len(r & h)/max(len(r),1):5.2f} % " for h in held.values()))
