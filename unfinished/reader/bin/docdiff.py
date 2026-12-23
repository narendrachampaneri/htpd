"""How the same document differs between two converters: counts of blocks, rows, cells, marks (no question is read)."""
import sys, re
from collections import Counter
from pathlib import Path
W = Path("/tmp/htpd-work/wt/reader")
sys.path[:0] = [str(W / "reader"), str(W)]
from htpd_reader import open_bundle
from htpd_reader.tokens import technical_tokens
R = Path("/tmp/htpd-work/reader-work")
MARK = re.compile(r"\[(>+|=+)\]")
def stats(b):
    c = Counter()
    for s in b.sections:
        c["sections"] += 1
        for blk in s.blocks:
            c[blk.kind] += 1
            if blk.kind == "table":
                rows = blk.rows()
                c["rows"] += len(rows)
                c["cells"] += sum(len(r) for r in rows)
                c["empty cells"] += sum(1 for r in rows for x in r if not x.strip())
                c["marks"] += len(MARK.findall(blk.text))
                c["rows with first cell empty"] += sum(1 for r in rows if not r[0].strip())
                c["2-col rows"] += sum(1 for r in rows if len(r) == 2)
                c["long rows (>60 words)"] += sum(1 for r in rows if len(" ".join(r).split()) > 60)
    return c
names = sys.argv[3].split(",")
for n in names:
    a, b = (open_bundle(R / v / f"{n}.htpd") if v != "eval" else open_bundle(W / "eval/bundles" / f"{n}.htpd") for v in sys.argv[1:3])
    sa, sb = stats(a), stats(b)
    print("==", n)
    for k in sorted(set(sa) | set(sb)):
        print(f"  {k:28} {sa[k]:6} -> {sb[k]:6}")
    ta = {s.id: s for s in a.sections}; tb = {s.id: s for s in b.sections}
    print("  ids only in A", len(set(ta) - set(tb)), "only in B", len(set(tb) - set(ta)))
    changed = [i for i in ta if i in tb and ta[i].text != tb[i].text]
    lost = Counter(); gain = Counter()
    for i in changed:
        x, y = Counter(technical_tokens(ta[i].text)), Counter(technical_tokens(tb[i].text))
        lost.update(x - y); gain.update(y - x)
    print("  sections with other text", len(changed), "words that left a section", sum(lost.values()), "that came into one", sum(gain.values()))
