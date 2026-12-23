"""Train a tiny heading model on the TRAIN articles, choose its threshold there, measure once on the TEST articles.
Same heading measure as score_pmc.py. usage: train_lines.py [docs_for_training]"""
import sys, os, pickle, collections, numpy as np, time, warnings; warnings.filterwarnings("ignore")
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lines import strip, F
from pmc_truth import key
from sklearn.neural_network import MLPClassifier
from sklearn.ensemble import HistGradientBoostingClassifier
D = "/tmp/htpd-work/data/"; tr = pickle.load(open(D+"lines-train.pkl","rb")); te = pickle.load(open(D+"lines-test.pkl","rb"))
ids = {r["id"] for r in te}; tr = [r for r in tr if r["id"] not in ids]
rng = np.random.default_rng(0); tr = [tr[i] for i in rng.permutation(len(tr))]
if len(sys.argv) > 1: tr = tr[:int(sys.argv[1])]
BACK = {"references","acknowledgments","acknowledgements","acknowledgment","acknowledgement","funding","abstract","keywords","conflictofinterest","conflictsofinterest","authorcontributions","dataavailability","supplementarymaterial","appendix","competinginterests","introduction","declarationofcompetinginterest","dataavailabilitystatement","abbreviations","publishersnote","conflictofintereststatement","ethicsstatement","supportinginformation","supplementaryinformation","ethicalapproval","disclosures","consent"}
def titles(r, p, th):
    out = []; prev = None
    for (i, runin, t, pg, st, y, x), q in zip(r["meta"], p):
        if q < th: continue
        if runin == 0 and prev and prev[0] == i - 1 and prev[1] == st and prev[2] == pg and len(prev[3].split()) + len(t.split()) <= 30: prev = (i, st, pg, prev[3] + " " + t); out[-1] = prev[3]; continue
        if runin and out and prev and prev[0] == i: continue
        prev = (i, st, pg, t); out.append(t)
    return out
def measure(rs, ps, th):
    f = n = o = e = 0
    for r, p in zip(rs, ps):
        out = [strip(t) for t in titles(r, p, th)]; oh = collections.Counter(out); allt = set(r["titles"]) | BACK; used = collections.Counter()
        for h in map(strip, r["T"]):
            n += 1
            if used[h] < oh[h]: used[h] += 1; f += 1
        o += len(out); e += sum(1 for t in out if t not in allt and not any(len(a) > 12 and len(t) > 12 and (a.startswith(t) or t.startswith(a)) for a in allt))
    return f / max(n, 1), e / max(o, 1), o
def F1(m): rc, pr = m[0], 1 - m[1]; return 2 * rc * pr / max(rc + pr, 1e-9)
cut = max(4, len(tr) // 5); va, fit = tr[:cut], tr[cut:]
X = np.array([x for r in fit for x in r["X"]], float); y = np.array([v for r in fit for v in r["y"]])
keep = np.where((y == 1) | (rng.random(len(y)) < .35))[0]; mu, sd = X.mean(0), X.std(0) + 1e-6
Z = lambda r: (np.array(r["X"], float) - mu) / sd
print(f"train {len(fit)} docs, {len(keep)} lines ({int(y.sum())} headings); threshold chosen on {len(va)} other training docs; test {len(te)} docs")
for name, m in [("small network (40-24-1)", MLPClassifier((24,), alpha=1e-3, max_iter=40, early_stopping=True, random_state=1)), ("gradient-boosted trees", HistGradientBoostingClassifier(max_iter=150, random_state=1))]:
    t = time.time(); m.fit((X[keep] - mu) / sd, y[keep]); pv = [m.predict_proba(Z(r))[:, 1] for r in va]
    th = max(np.arange(.15, .95, .05), key=lambda h: F1(measure(va, pv, h))); pt = [m.predict_proba(Z(r))[:, 1] for r in te]; a = measure(te, pt, th)
    low = sum(1 for r, p in zip(te, pt) if len(r["T"]) >= 4 and measure([r], [p], th)[0] < .25)
    size = sum(w.size for w in m.coefs_) + sum(w.size for w in m.intercepts_) if hasattr(m, "coefs_") else None
    print(f"  {name:26} threshold {th:.2f} -> TEST headings found {a[0]:.3f}, false {a[1]:.3f} of {a[2]}, F1 {F1(a):.3f}; collapsed docs {low}; {time.time()-t:.0f}s" + (f"; {size} weights (~{size*4/1024:.0f} KB)" if size else ""))
print("  HTPD rules (score_pmc.py)   -> TEST headings found 0.772, false 0.144, F1 %.3f; collapsed docs 14" % F1((.772, .144)))
