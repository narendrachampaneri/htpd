"""Which outputs differ between two converters, and by which lines? usage: changed.py A B [lines] [only-path-part]"""
import sys, glob, difflib
a, b = sys.argv[1:3]; n = int(sys.argv[3]) if len(sys.argv) > 3 else 6; part = sys.argv[4] if len(sys.argv) > 4 else ""
total = 0
read = lambda p: [l for l in open(p, encoding="utf-8", errors="replace").read().splitlines() if not l.startswith("generated: ")]
for f in sorted(glob.glob(f"data/*/*/{a}.htpd")):
    if part not in f: continue
    x = read(f); y = read(f.replace(a + ".htpd", b + ".htpd"))
    if x == y: continue
    total += 1
    d = [l for l in difflib.unified_diff(x, y, lineterm="", n=0) if l[:1] in "+-" and l[:3] not in ("+++", "---") and l[1:].strip() and "<!-- htpd" not in l and '"content_sha256"' not in l]
    print(f"== {f}: -{sum(l[0]=='-' for l in d)} +{sum(l[0]=='+' for l in d)}")
    for l in d[:n]: print("    " + l[:170])
print(total, "documents differ")
