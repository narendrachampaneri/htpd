"""Train and compare: leave-one-document-out on my questions, and the tuning split. No test document is ever loaded."""
import os
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1"); os.environ.setdefault("OMP_NUM_THREADS", "1")
from common import *
import numpy as np, pickle, time
from ext import NAMES, FEATURES
GROUPS = [["riscv-isa"], ["riscv-sbi"], ["riscv-psabi"], ["riscv-plic"], ["devicetree"], ["openrisc"], ["pulpino", "pulpissimo"], ["neorv32"], ["zipcpu"], ["wishbone"], ["bbb-srm"]]
_D = {}
def data(name, tag="a"):
    if (name, tag) not in _D: _D[name, tag] = pickle.load(open(R / "lab/cache" / f"{name}-{tag}.pkl", "rb"))
    return _D[name, tag]
def pack(qs, feats, K, need=True):
    """padded arrays of questions whose right section is among the first K"""
    ix = [NAMES.index(f) for f in feats]; keep = [q for q in qs if (not need or q[3][:K].any()) and len(q[3][:K]) > 1]
    X = np.zeros((len(keep), K, len(ix)), np.float32); M = np.zeros((len(keep), K), bool); Y = np.zeros((len(keep), K), np.float32)
    for n, q in enumerate(keep):
        m = min(K, len(q[3])); X[n, :m] = q[2][:m][:, ix]; Y[n, :m] = q[3][:m]; M[n, :m] = q[4][:m] == 0
    return keep, X, Y, M
def fit(X, Y, M, w, seeds, hidden=16, epochs=60, lr=3e-3, l2=1e-4, batch=64):
    mean = X[M].mean(0); scale = X[M].std(0); scale[scale == 0] = 1
    Z = ((X - mean) / scale).astype(np.float32); T = Y / np.maximum(Y.sum(1, keepdims=True), 1e-9); n = X.shape[2]; nets = []
    for seed in seeds:
        rng = np.random.default_rng(seed)
        P = [rng.normal(0, 1 / np.sqrt(n), (n, hidden)).astype(np.float32), np.zeros(hidden, np.float32), rng.normal(0, 1 / np.sqrt(hidden), hidden).astype(np.float32)]
        m1 = [np.zeros_like(p) for p in P]; m2 = [np.zeros_like(p) for p in P]; t = 0; order = np.arange(len(X))
        for _ in range(epochs):
            rng.shuffle(order)
            for s in range(0, len(order), batch):
                q = order[s:s + batch]; z = Z[q]; pre = z @ P[0] + P[1]; h = np.maximum(pre, 0); o = h @ P[2]
                o = np.where(M[q], o, -1e9); e = np.exp(o - o.max(1, keepdims=True)); e /= e.sum(1, keepdims=True)
                go = (e - T[q]) * w[q][:, None] / len(q); go = np.where(M[q], go, 0)
                gh = (go[..., None] * P[2]) * (pre > 0)
                zf = z.reshape(-1, n)
                G = [zf.T @ gh.reshape(-1, hidden) + l2 * P[0], gh.sum((0, 1)), h.reshape(-1, hidden).T @ go.reshape(-1) + l2 * P[2]]
                t += 1
                for i, g in enumerate(G):
                    m1[i] = .9 * m1[i] + .1 * g; m2[i] = .999 * m2[i] + .001 * g * g
                    P[i] = P[i] - lr * (m1[i] / (1 - .9 ** t)) / (np.sqrt(m2[i] / (1 - .999 ** t)) + 1e-8)
        nets.append(P)
    return mean, scale, nets
def score(model, X):
    mean, scale, nets = model; z = (X - mean) / scale
    return sum(np.maximum(z @ p[0] + p[1], 0) @ p[2] for p in nets) / len(nets)
def ranks(model, qs, feats, K):
    """place of the right section: the first K re-ordered, the rest as it stood"""
    ix = [NAMES.index(f) for f in feats]; out = []
    for q in qs:
        s = score(model, q[2][:K][:, ix]); order = np.argsort(-s, kind="stable"); y = q[3][:K][order]
        if y.any(): out.append(int(np.argmax(y)) + 1)
        elif q[3].any(): out.append(int(np.argmax(q[3])) + 1)
        else: out.append(None)
    return out
def summary(rk):
    n = len(rk); at = lambda k: sum(1 for r in rk if r and r <= k) / n
    return np.array([at(1), at(5), at(10), sum(1 / r for r in rk if r) / n])
WEIGHT = {"title": 0.3, "table": 1.0, "term": 1.0, "file": 3.0}
def run(label, feats, K=20, weight=WEIGHT, docs=TRAIN, tag="a", lodo=True, seeds=5, nets=5, lodo_seeds=2, **kw):
    t0 = time.time(); docs = list(docs)
    def make(names):
        qs = [q for n in names for q in data(n, tag) if weight.get(q[1], 0) > 0]
        keep, X, Y, M = pack(qs, feats, K); return X, Y, M, np.array([weight[q[1]] for q in keep], np.float32)
    line = f"{label:44}"
    if lodo:
        S = []; per = {}
        for s in range(lodo_seeds):
            allr = []
            for g in GROUPS:
                names = [n for n in docs if n not in g]; X, Y, M, w = make(names)
                model = fit(X, Y, M, w, range(100 * s, 100 * s + nets), **kw)
                held = [q for n in g for q in data(n, tag) if q[1] == "file"]; rk = ranks(model, held, feats, K); allr += rk
                per.setdefault(g[0], []).append(summary(rk))
            S.append(summary(allr))
        a = np.mean(S, 0); line += f" | out {a[0]:.3f} {a[1]:.3f} {a[2]:.3f} mrr {a[3]:.3f}"
    X, Y, M, w = make(docs); T = []; tq = {n: data(n, tag) for n in TUNE}
    for s in range(seeds):
        model = fit(X, Y, M, w, range(100 * s, 100 * s + nets), **kw)
        T.append(summary([r for n in TUNE for r in ranks(model, tq[n], feats, K)]))
    T = np.array(T); a = T.mean(0)
    line += f" | tune {a[0]:.3f} ({T[:,0].min():.3f}-{T[:,0].max():.3f}) {a[1]:.3f} ({T[:,1].min():.3f}-{T[:,1].max():.3f}) {a[2]:.3f} mrr {a[3]:.3f}  [{len(X)} q, {time.time()-t0:.0f} s]"
    print(line, flush=True)
    return T
BASE = list(FEATURES)
if __name__ == "__main__":
    base = lambda name: [q for q in data(name)]
    # without any re-ranker
    allr = [r for g in GROUPS for n in g for q in data(n) if q[1] == "file" for r in [int(np.argmax(q[3])) + 1 if q[3].any() else None]]
    tr = [int(np.argmax(q[3])) + 1 if q[3].any() else None for n in TUNE for q in data(n)]
    print("first stage alone (words + stems, no stopwords)   out", summary(allr).round(3), "tune", summary(tr).round(3))
    run("14 features, rules of riscv-isa only", BASE, 20, {"title": .3, "table": 1, "term": 1}, ["riscv-isa"], lodo=False)
    run("14 features, rules of all documents", BASE, 20, {"title": .3, "table": 1, "term": 1})
    run("14 features, rules + my questions x1", BASE, 20, {"title": .3, "table": 1, "term": 1, "file": 1})
    run("14 features, rules + my questions x3", BASE, 20)
    run("14 features, only my questions", BASE, 20, {"file": 1})
    run("all features, rules + mine x3", list(NAMES), 20)
    run("all features, rules + mine x3, 30 cand.", list(NAMES), 30)
