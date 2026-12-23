"""compare.py A B: headings of two outputs of the same documents against the publisher's text (articles) and side by side (web PDFs)."""
import sys, os, json, re, collections, difflib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pathlib import Path
from pmc_truth import truth, key
from md_blocks import from_htpd
from judge2 import BACK, strip
D = Path("/tmp/htpd-work/data"); A, B = sys.argv[1:3]; show = int(sys.argv[3]) if len(sys.argv) > 3 else 12
def heads(f): return [b[2] for b in from_htpd(f) if b[0] == "h"]
def score(T, H):
    allt = {strip(x) for x in T["all_titles"]} | set(T["all_titles"]) | {key(x) for x in T["all_titles"]} | BACK | {key(T["title"])}
    s = [strip(h) for h in H]; oh = collections.Counter(s); used = collections.Counter(); g = 0
    for h in (strip(h) for h, _ in T["headings"]):
        if used[h] < oh[h]: used[h] += 1; g += 1
    bad = [h for h, k in zip(H, s) if k not in allt and key(h) not in allt and not any(len(a) > 12 and len(k) > 12 and (a.startswith(k) or k.startswith(a)) for a in allt)]
    return g, len(T["headings"]), bad, len(H)
def f1(r): f = r[0]/max(1,r[1]); e = r[2]/max(1,r[3]); return 2*f*(1-e)/max(1e-9,f+1-e)
for name in ("pmctrain", "pmc"):
    tot = {A: [0]*5, B: [0]*5}; better, worse = [], []; changed = 0
    for d in sorted((D/name).iterdir()):
        if json.loads((d/"a.json").read_text()).get("is_historical_ocr") or not (d/A).exists() or not (d/B).exists(): continue
        if name == "pmctrain" and (D/"pmc"/d.name).exists(): continue
        T = truth(str(d/"a.xml"))
        if not T["paras"]: continue
        r = {}
        for t in (A, B):
            H = heads(d/t); g, n, bad, m = score(T, H); r[t] = (g, n, len(bad), m, H, bad)
            for i, v in enumerate((g, n, len(bad), m, n >= 4 and g < .25*n)): tot[t][i] += v
        if r[A][4] != r[B][4]:
            changed += 1; x, y = f1(r[A]), f1(r[B])
            (better if y > x + 1e-9 else worse if y < x - 1e-9 else []).append((y - x, d.name, r[A], r[B]))
    print(f"== {name}: {changed} documents with other headings, {len(better)} better, {len(worse)} worse")
    for t in (A, B):
        a = tot[t]; print(f"   {t:12} found {a[0]/a[1]:.3f} of {a[1]}   false {a[2]/a[3]:.3f} of {a[3]}   F1 {f1(a):.3f}   documents with hardly any heading right {a[4]}")
    for dd, n, x, y in sorted(worse)[:show]:
        print(f"   WORSE {n} {dd:+.2f}: found {x[0]}->{y[0]} of {x[1]}, false {x[2]}->{y[2]}")
        gone = [h for h in x[4] if h not in y[4]]; new = [h for h in y[4] if h not in x[4]]
        print("       gone:", gone[:6], "\n       new:", new[:6])
print("== web PDFs (no truth: the changed headings)")
for d in sorted((D/"wild").iterdir()):
    if not (d/A).exists() or not (d/B).exists(): continue
    try: x = heads(d/A)
    except Exception as e: x = None; print("  ", d.name, A, "cannot be read"); 
    try: y = heads(d/B)
    except Exception as e: y = None; print("  ", d.name, B, "cannot be read")
    if x is None or y is None or x == y: continue
    print("  ", d.name, "gone:", [h for h in x if h not in y][:8], "new:", [h for h in y if h not in x][:8])
