"""Cut every different glyph of every PDF out of the drawn page (what a person sees), with the character the PDF claims it is.
usage: glyphs.py DATA OUT.pkl   (4 processes; at most 14 pages per document)"""
import sys, os, json, pickle, collections, numpy as np, pymupdf
from multiprocessing import Pool
N = 24; Z = 3.0
def one(a):
    D, d = a; out = {}; cnt = collections.Counter()
    try:
        if json.load(open(f"{D}/{d}/a.json")).get("is_historical_ocr"): return None
        doc = pymupdf.open(f"{D}/{d}/a.pdf")
        for pn, page in enumerate(doc):
            if pn >= 14: break
            want = []
            for sp in page.get_texttrace():
                if sp.get("type") == 3 or abs(sp["dir"][1]) > .01 or sp["dir"][0] < .9 or not 5 <= sp["size"] <= 40: continue
                for (u, gid, o, bb) in sp["chars"]:
                    if u in (9, 10, 13, 32, 160, 173) or gid < 0: continue
                    k = (sp["font"], gid, u); cnt[k] += 1
                    if k not in out or out[k][1] < 2 and sp["size"] > out[k][2] + 1: want.append((k, sp["size"], o, bb)); out[k] = (None, out.get(k, (0, 0, 0))[1] + 1, sp["size"])
            if not want: continue
            m = page.derotation_matrix if page.rotation else None
            if page.rotation: continue
            px = page.get_pixmap(matrix=pymupdf.Matrix(Z, Z), colorspace=pymupdf.csGRAY, alpha=False)
            im = 255 - np.frombuffer(px.samples, np.uint8).reshape(px.h, px.stride)[:, :px.w].astype(np.float32)
            ox0, oy0 = page.cropbox.x0 * 0, page.cropbox.y0 * 0
            for k, s, o, bb in want:
                x0, y0, w = (o[0] - .12 * s) * Z, (o[1] - .92 * s) * Z, 1.24 * s * Z
                xs = x0 + (np.arange(N * 3) + .5) * w / (N * 3); ys = y0 + (np.arange(N * 3) + .5) * w / (N * 3)
                xi = np.clip(xs.astype(int), 0, px.w - 1); yi = np.clip(ys.astype(int), 0, px.h - 1); g = im[np.ix_(yi, xi)].copy()
                g[:, (xs < (bb[0] - .03 * s) * Z) | (xs > (bb[2] + .03 * s) * Z)] = 0
                g = g.reshape(N, 3, N, 3).mean((1, 3)); mx = g.max()
                if mx < 40: continue
                out[k] = (np.clip(g * 255 / mx, 0, 255).astype(np.uint8), out[k][1], s)
        return d, [(k, v[0], cnt[k]) for k, v in out.items() if v[0] is not None]
    except Exception as e: return ("ERR " + d, repr(e)[:150])
if __name__ == "__main__":
    D, out = sys.argv[1:3]
    with Pool(4) as p: R = [r for r in p.imap_unordered(one, [(D, d) for d in sorted(os.listdir(D))], chunksize=2) if r]
    print([r for r in R if r[0].startswith("ERR")][:3]); R = sorted(r for r in R if not r[0].startswith("ERR"))
    pickle.dump(R, open(out, "wb")); print(len(R), "docs,", sum(len(r[1]) for r in R), "different glyphs, standing for", sum(x[2] for r in R for x in r[1]), "characters")
