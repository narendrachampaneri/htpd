"""every heading with a bar after its number, in all outputs: read them by eye"""
import sys, os, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pathlib import Path
from md_blocks import from_htpd
for n in ("pmctrain", "pmc", "wild"):
    for d in sorted(Path("data/" + n).iterdir()):
        f = d / sys.argv[1]
        if not f.exists(): continue
        try: H = [b[2] for b in from_htpd(f) if b[0] == "h" and re.match(r"^\d+(\.\d+)*\s*\|", b[2])]
        except Exception: continue
        if H: print(n, d.name, len(H), H[:40])
