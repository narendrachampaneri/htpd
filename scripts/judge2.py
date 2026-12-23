"""Rules, tiny model, and both together: ONE measure for all (the same as score_pmc.py).
All settings are chosen on training articles; the test articles are measured once per method."""
import sys, os, numpy as np, collections, warnings, pickle, time; warnings.filterwarnings("ignore")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pathlib import Path
from sklearn.neural_network import MLPClassifier
from pmc_truth import key
from md_blocks import from_htpd
import re
strip = lambda s: key(re.sub(r"^\s*(?:\d+(?:\.\d+)*\.?|[IVX]+\.|[A-Z]\.)\s*[|│]?\s+", "", s))
D = "/tmp/htpd-work/data/"
FN = sys.argv[1] if len(sys.argv) > 1 else "fast.htpd"
BACK = {"references","acknowledgments","acknowledgements","acknowledgment","acknowledgement","funding","abstract","keywords","conflictofinterest","conflictsofinterest","authorcontributions","dataavailability","supplementarymaterial","appendix","competinginterests","introduction","declarationofcompetinginterest","dataavailabilitystatement","abbreviations","publishersnote","conflictofintereststatement","ethicsstatement","supportinginformation","supplementaryinformation","ethicalapproval","disclosures","consent"}
tr = pickle.load(open(D+"lines-train.pkl","rb")); te = pickle.load(open(D+"lines-test.pkl","rb"))
ids = {r["id"] for r in te}; tr = [r for r in tr if r["id"] not in ids]
rng = np.random.default_rng(0); tr = [tr[i] for i in rng.permutation(len(tr))]
def titles(r, p, th):
    out = []; prev = None
    for (i, runin, t, pg, st, y, x), q in zip(r["meta"], p):
        if q < th: continue
        if runin == 0 and prev and prev[0] == i - 1 and prev[1] == st and prev[2] == pg and len(prev[3].split()) + len(t.split()) <= 30: prev = (i, st, pg, prev[3] + " " + t); out[-1] = prev[3]; continue
        if runin and out and prev and prev[0] == i: continue
        prev = (i, st, pg, t); out.append(t)
    return out
def one(r, out):
    allt = set(r["titles"]) | BACK; s = [strip(t) for t in out]; oh = collections.Counter(s); used = collections.Counter(); g = 0
    for h in map(strip, r["T"]):
        if used[h] < oh[h]: used[h] += 1; g += 1
    bad = sum(1 for raw, t in zip(out, s) if t not in allt and key(raw) not in allt and not any(len(a) > 12 and len(t) > 12 and (a.startswith(t) or t.startswith(a)) for a in allt))
    return g, len(r["T"]), bad, len(out), len(r["T"]) >= 4 and g / max(1, len(r["T"])) < .25
def total(rows):
    a = np.array(rows, float); f = a[:,0].sum()/a[:,1].sum(); e = a[:,2].sum()/max(1,a[:,3].sum()); return f, e, 2*f*(1-e)/max(1e-9, f+1-e), int(a[:,4].sum()), int(a[:,3].sum())
def model(fit, seed=1):
    X = np.array([x for r in fit for x in r["X"]], float); y = np.array([v for r in fit for v in r["y"]]); g = np.random.default_rng(seed)
    keep = np.where((y == 1) | (g.random(len(y)) < .35))[0]; mu, sd = X.mean(0), X.std(0) + 1e-6
    m = MLPClassifier((24,), alpha=1e-3, max_iter=40, early_stopping=True, random_state=seed).fit((X[keep]-mu)/sd, y[keep])
    return lambda r: m.predict_proba((np.array(r["X"], float)-mu)/sd)[:, 1]
def prep(rs, d, prob):
    o = []
    for r in rs:
        f = Path(f"{D}{d}/{r['id']}/{FN}")
        if not f.exists(): continue
        H = [b[2] for b in from_htpd(f) if b[0] == "h"]; p = prob(r); best = collections.defaultdict(float)
        for (i, ri, t, *_), q in zip(r["meta"], p): k = strip(t); best[k] = max(best[k], q)
        def sup(h):
            k = strip(h); return best[k] if k in best else max((q for t, q in best.items() if len(t) > 8 and k.startswith(t)), default=0.)
        o.append((r, p, H, [sup(h) for h in H]))
    return o
rules = lambda it: it[2]
def judge(tau, th, drop):
    def pick(it):
        r, p, H, s = it; M = titles(r, p, th); ok = np.mean([x >= .3 for x in s]) if s else 0
        if ok < tau or len(H) < .35 * len(M): return M
        return [h for h, x in zip(H, s) if x >= drop]
    return pick
if __name__ == "__main__":
    t0 = time.time(); half = len(tr) // 2; A, B = tr[:half], tr[half:]
    # settings: each half of the training articles is judged by a model that never saw it
    pa, pb = model(B), model(A); val = prep(A, "pmctrain", pa) + prep(B, "pmctrain", pb)
    th = max(np.arange(.15, .95, .05), key=lambda h: total([one(i[0], titles(i[0], i[1], h)) for i in val])[2])
    grid = [(t, h, d) for t in (.2, .35, .5, .65) for h in (.4, .5, .6, .7) for d in (0, .02, .05, .1)]
    best = max(grid, key=lambda a: total([one(i[0], judge(*a)(i)) for i in val])[2])
    print(f"settings from {len(val)} training articles: model threshold {th:.2f}, judge {best}")
    full = model(tr); test = prep(te, "pmc", full)
    for where, items in (("TRAINING articles (each unseen by its model)", val), ("TEST articles", test)):
        print(where, len(items)); keepd = {}
        for n, pk in (("rules only (today)", rules), ("tiny model only", lambda it: titles(it[0], it[1], th)), ("rules + judge", judge(*best))):
            rows = [one(i[0], pk(i)) for i in items]; keepd[n] = np.array(rows, float); a = total(rows)
            print(f"   {n:20} found {a[0]:.3f}  false {a[1]:.3f} of {a[4]}  F1 {a[2]:.3f}  collapsed docs {a[3]}")
        g = np.random.default_rng(3); n = len(items)
        for other in ("tiny model only", "rules + judge"):
            d = [total(keepd[other][ix])[2] - total(keepd["rules only (today)"][ix])[2] for ix in (g.integers(0, n, n) for _ in range(1000))]
            print(f"      F1 change, {other} minus rules: 95% range {np.percentile(d,2.5):+.3f} .. {np.percentile(d,97.5):+.3f}")
    print(f"{time.time()-t0:.0f}s")
