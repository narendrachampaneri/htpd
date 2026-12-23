"""Train a small network to read a glyph by its SHAPE; then find glyphs whose claimed character is wrong. Checked against the publisher XML."""
import pickle, collections, numpy as np, time, sys, re, html, warnings; warnings.filterwarnings("ignore")
from sklearn.neural_network import MLPClassifier
D = "/tmp/htpd-work/data/"
CAN = {c: g[0] for g in ("μµ", "°º˚∘", "·∙⋅", "~∼˜", "Δ∆", "ΩΩ", "Σ∑", "Π∏", "βß", "εɛ", "φϕ", "-‐‑", "‘ʻ", "’ʼ", "AΑА", "BΒВ", "EΕЕ", "HΗН", "KΚК", "MΜМ", "NΝ", "OΟО", "PΡР", "TΤТ", "XΧХ", "oοо", "aа", "eе", "cс", "pр", "xх", "vν", "•●") for c in g}
canon = lambda u: CAN.get(chr(u), chr(u))
GRP = {c: g for g in ("lI|1ıi!", "O0oDQ", "-–−—_", "'’‘,′`´ʹ", '"”“″', "·•.", "S5s", "Zz", "Cc(", "Vv", "Ww", "Xx×", "Uu", "Kkκ", "Pp", "tτ", "/⁄", "<‹", ">›", "~≈", "aαɑ", "vνυ", "wω", "uµμ", ":;", "Bβ", "*∗", "yγ", "[]|", "fﬁﬂﬀ", "¼½¾", "°oO0") for c in g}
def alike(a, b): return a == b or any(a in g and b in g for g in ("lI|1ı!i[]", "O0oDQ", "-–−—_¯", "'’‘,′`´", '"”“″', "·•.", "S5s", "Zz2", "Cc(", "Vv", "Ww", "Xx×", "Uu", "Kkκ", "Pp", "tτ", "/⁄", "<‹", ">›", "~≈", "vνυ", "wω", ":;", "*∗", "Yy", "fﬁﬂﬀ", "9g", "6b", "rг", "nη", "∣|lI1", "Φφ", "Θθ"))
bad = lambda u: u < 32 or 127 <= u < 160 or 0xE000 <= u <= 0xF8FF or u >= 0xFFF0
tr = pickle.load(open(D + "glyphs-train.pkl", "rb")); te = pickle.load(open(D + "glyphs-test.pkl", "rb")); ids = {d for d, _ in te}; tr = [r for r in tr if r[0] not in ids]
dc = collections.defaultdict(set)
for d, g in tr:
    for (f, gid, u), im, n in g:
        if not bad(u): dc[canon(u)].add(d)
cls = sorted(c for c, s in dc.items() if len(s) >= 6); ci = {c: i for i, c in enumerate(cls)}
X = []; y = []; rng = np.random.default_rng(0)
for d, g in tr:
    for (f, gid, u), im, n in g:
        if not bad(u) and canon(u) in ci: X.append(im.ravel()); y.append(ci[canon(u)])
X = np.array(X, np.float32) / 255; y = np.array(y); num = collections.Counter(y.tolist())
# common letters are thinned out, rare symbols repeated with small shifts, so every class has a voice
idx = np.concatenate([rng.choice(ix := np.where(y == c)[0], min(len(ix), 700), replace=False) if num[c] >= 250 else rng.choice(np.where(y == c)[0], 250) for c in num])
def shift(A):
    B = A.reshape(-1, 24, 24).copy(); dx, dy = rng.integers(-1, 2, len(B)), rng.integers(-1, 2, len(B))
    for i in range(len(B)): B[i] = np.roll(B[i], (dy[i], dx[i]), (0, 1))
    return B.reshape(len(B), -1)
Xt = np.concatenate([X[idx], shift(X[idx])]); yt = np.concatenate([y[idx], y[idx]])
t = time.time(); m = MLPClassifier((96,), alpha=1e-4, batch_size=256, learning_rate_init=1.5e-3, max_iter=int(sys.argv[1]) if len(sys.argv) > 1 else 9, random_state=1).fit(Xt, yt)
w = sum(a.size for a in m.coefs_) + sum(a.size for a in m.intercepts_)
print(f"training glyphs {len(yt)}, {len(cls)} characters, {w} weights (~{w/1024:.0f} KB with 1 byte each), {time.time()-t:.0f}s on CPU")
pickle.dump((m, cls), open(D + "glyph-model.pkl", "wb"))
ok = n = okc = 0; sym = collections.Counter(); prop = []
for d, g in te:
    P = m.predict_proba(np.array([im.ravel() for _, im, _ in g], np.float32) / 255); top = P.argmax(1)
    for ((f, gid, u), im, k), p, j in zip(g, P, top):
        a = canon(u) if not bad(u) else None; b = cls[j]
        if a in ci: n += 1; ok += alike(a, b); okc += a == b; sym[a, "n"] += 1; sym[a, "ok"] += alike(a, b)
        if a is None or (a in ci and not alike(a, b)): prop.append((d, f, gid, u, b, float(p[j]), k, float(p[ci[a]]) if a in ci else 0.))
print(f"TEST glyphs {n}: same character {okc/n:.4f}, same or look-alike {ok/n:.4f}")
print("symbols (right/all):", {c: f"{sym[c,'ok']}/{sym[c,'n']}" for c in "μ±°×αβγδκλσ≥≤→−–" if sym[c, "n"]})
pickle.dump(prop, open(D + "glyph-proposals.pkl", "wb")); print("claims the shape disagrees with:", len(prop), "of", n)
