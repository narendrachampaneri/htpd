"""Rules + judge: keep the converter's headings unless the tiny model says they look wrong; then take the model's.
All settings chosen on training articles; the test articles are measured once."""
import sys, os, numpy as np, collections, warnings; warnings.filterwarnings("ignore")
sys.argv = ["x"]; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import io, contextlib
with contextlib.redirect_stdout(io.StringIO()): import train_lines as T
from md_blocks import from_htpd; from pathlib import Path; from lines import strip
m = T.MLPClassifier((24,), alpha=1e-3, max_iter=40, early_stopping=True, random_state=1).fit((T.X[T.keep]-T.mu)/T.sd, T.y[T.keep])
def prep(rs, d):
    o = []
    for r in rs:
        f = Path(f"{T.D}{d}/{r['id']}/fast.htpd")
        if not f.exists(): continue
        H = [b[2] for b in from_htpd(f) if b[0] == "h"]; p = m.predict_proba(T.Z(r))[:, 1]; best = collections.defaultdict(float)
        for (i, ri, t, *_), q in zip(r["meta"], p): k = strip(t); best[k] = max(best[k], q)
        def sup(h):
            k = strip(h); return best[k] if k in best else max((q for t, q in best.items() if len(t) > 8 and (k.startswith(t))), default=0.)
        o.append((r, p, H, [sup(h) for h in H]))
    return o
def meas(items, pick):
    f = n = o = e = low = 0
    for it in items:
        r = it[0]; out = [strip(t) for t in pick(it)]; oh = collections.Counter(out); allt = set(r["titles"]) | T.BACK; used = collections.Counter(); g = 0
        for h in map(strip, r["T"]):
            n += 1
            if used[h] < oh[h]: used[h] += 1; g += 1
        f += g; low += len(r["T"]) >= 4 and g / len(r["T"]) < .25; o += len(out)
        e += sum(1 for t in out if t not in allt and not any(len(a) > 12 and len(t) > 12 and (a.startswith(t) or t.startswith(a)) for a in allt))
    return f/n, e/max(o,1), o, low
rules = lambda it: it[2]
def judge(tau, th, drop):
    def pick(it):
        r, p, H, s = it; M = T.titles(r, p, th); ok = np.mean([x >= .3 for x in s]) if s else 0
        if ok < tau or len(H) < .35 * len(M): return M
        return [h for h, x in zip(H, s) if x >= drop]
    return pick
tr = prep(T.va + T.fit[:120], "pmctrain"); te = prep(T.te, "pmc")
best = max(((t, h, d) for t in (.2, .35, .5, .65) for h in (.4, .5, .6, .7) for d in (0, .02, .05, .1)), key=lambda a: T.F1(meas(tr, judge(*a))))
print("settings chosen on", len(tr), "training articles:", best)
for n, pk in (("rules only (today)", rules), ("tiny model only", lambda it: T.titles(it[0], it[1], .5)), ("rules + judge", judge(*best))):
    a = meas(te, pk); print(f"  TEST {len(te)} docs  {n:20} found {a[0]:.3f}  false {a[1]:.3f} of {a[2]}  F1 {T.F1(a):.3f}  collapsed docs {a[3]}")
