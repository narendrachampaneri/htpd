"""Lines of a PDF with style and geometry numbers (no words are used as features), labelled from the publisher XML.
usage: lines.py DATA OUT.pkl  (4 processes)"""
import sys, os, re, pickle, collections, json, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pymupdf
from multiprocessing import Pool
from pmc_truth import truth, key
strip = lambda s: key(re.sub(r"^\s*(?:\d+(?:\.\d+)*\.?|[IVX]+\.|[A-Z]\.)\s*[|│]?\s+", "", s))
F = ("rel_size bold bold_signal italic other_font other_color style_share style_lines style_short words chars dot colon comma numbered num_depth caps title_case lower_start "
     "gap_above gap_below width_rel left_rel center top bottom repeated digits refish same_prev same_next next_body prev_body caption after_refs page_first runin run_same style_pages list_run").split()
def lines_of(path):
    doc = pymupdf.open(path); L = []
    for pn, page in enumerate(doc):
        if pn > 45: break
        H, W = page.rect.height or 1, page.rect.width or 1
        for b in page.get_text("dict", flags=pymupdf.TEXT_PRESERVE_LIGATURES)["blocks"]:
            for l in b.get("lines", []):
                sp = [s for s in l["spans"] if s["text"].strip()]
                if not sp or abs(l["dir"][1]) > .1: continue
                def st(s):
                    n = s["font"].lower(); return (round(s["size"] * 2) / 2, bool(s["flags"] & 16) or any(k in n for k in ("bold", "black", "heavy", "semib", "-bd", "demi")), bool(s["flags"] & 2) or "ital" in n or "obli" in n, s["font"], s["color"])
                w = collections.Counter()
                for s in sp: w[st(s)] += len(s["text"])
                main = w.most_common(1)[0][0]; txt = re.sub(r"\s+", " ", "".join(s["text"] for s in l["spans"])).strip()
                x0, y0, x1, y1 = l["bbox"]
                # leading part in another style: a heading run into its paragraph
                k = 0
                while k < len(sp) and st(sp[k])[1:3] == st(sp[0])[1:3]: k += 1
                lead = re.sub(r"\s+", " ", "".join(s["text"] for s in sp[:k])).strip() if k < len(sp) and (st(sp[0])[1] or st(sp[0])[2]) and st(sp[0])[1:3] != st(sp[k])[1:3] else ""
                L.append(dict(p=pn, x0=x0, y0=y0, x1=x1, y1=y1, W=W, H=H, st=main, t=txt, lead=lead, lst=st(sp[0])))
    return L
def feats(L):
    ch = collections.Counter(); ln = collections.Counter(); sh = collections.Counter(); pg = collections.defaultdict(set)
    size = collections.Counter(); fonts = collections.Counter(); col = collections.Counter(); boldch = 0
    for l in L:
        n = len(l["t"]); ch[l["st"]] += n; ln[l["st"]] += 1; sh[l["st"]] += len(l["t"].split()) <= 12; pg[l["st"]].add(l["p"]); size[l["st"][0]] += n; fonts[l["st"][3]] += n; col[l["st"][4]] += n; boldch += n * l["st"][1]
    tot = sum(ch.values()) or 1; body = size.most_common(1)[0][0]; bf = fonts.most_common(1)[0][0]; bc = col.most_common(1)[0][0]; bs = ch.most_common(1)[0][0]
    rep = collections.Counter(); 
    for t, p in {(re.sub(r"\d+", "#", l["t"].lower()), l["p"]) for l in L}: rep[t] += 1
    bypage = collections.defaultdict(list)
    for i, l in enumerate(L): bypage[l["p"]].append(i)
    wid = sorted(l["x1"] - l["x0"] for l in L if l["st"] == bs); cw = wid[int(len(wid) * .8)] if wid else 1
    refs = next((i for i, l in enumerate(L) if key(l["t"]) in ("references", "bibliography", "literaturecited") and i > len(L) * .3), 10**9)
    numrun = [bool(re.match(r"^\s*\[?\d{1,3}[\].]?\s", l["t"])) for l in L]; X = []
    for i, l in enumerate(L):
        up = dn = 9.0; left = l["x0"]
        for j in bypage[l["p"]]:
            m = L[j]
            if j == i or min(l["x1"], m["x1"]) - max(l["x0"], m["x0"]) <= 0: continue
            h = max(l["st"][0], 1)
            if m["y0"] >= l["y0"] + .5 * h: dn = min(dn, (m["y0"] - l["y1"]) / h)
            elif m["y0"] <= l["y0"] - .5 * h: up = min(up, (l["y0"] - m["y1"]) / h)
            if abs(m["y0"] - l["y0"]) < 200 and m["x1"] - m["x0"] > .6 * cw: left = min(left, m["x0"])
        prev, nxt = L[i-1] if i else None, L[i+1] if i + 1 < len(L) else None
        def row(t, s, runin):
            wd = t.split(); num = re.match(r"^\s*(\d+(?:\.\d+)*|[A-Z]|[IVX]+)[.)]?\s*[|│]?\s+\S", t); al = [c for c in t if c.isalpha()]
            k = 1
            while i + k < len(L) and L[i+k]["st"] == l["st"] and k < 12: k += 1
            q = 1
            while i - q >= 0 and L[i-q]["st"] == l["st"] and q < 12: q += 1
            nr = sum(numrun[max(0, i-6):i+7])
            return [s[0] / body, s[1], boldch / tot, s[2], s[3] != bf, s[4] != bc, math.log10(ch[s] / tot + 1e-5), math.log10(ln[s] + 1), sh[s] / max(1, ln[s]), min(len(wd), 40), min(len(t), 200), t.endswith("."), t.endswith(":"), t.endswith((",", ";", "-")), bool(num), num.group(1).count(".") + 1 if num else 0,
                    sum(c.isupper() for c in al) / max(1, len(al)), sum(w[:1].isupper() for w in wd) / max(1, len(wd)), t[:1].islower(), min(up, 9), min(dn, 9), (l["x1"] - l["x0"]) / max(cw, 1), (l["x0"] - left) / max(cw, 1), abs((l["x0"] + l["x1"]) / 2 - l["W"] / 2) / l["W"], l["y0"] / l["H"] < .08, l["y1"] / l["H"] > .92,
                    min(rep[re.sub(r"\d+", "#", l["t"].lower())], 10), sum(c.isdigit() for c in t) / max(1, len(t)), bool(re.search(r"doi|https?:|et al|\(\d{4}\)|\b(19|20)\d\d[;,.)]", t)), bool(prev and prev["st"] == l["st"]), bool(nxt and nxt["st"] == l["st"]), bool(nxt and nxt["st"] == bs), bool(prev and prev["st"] == bs),
                    bool(re.match(r"^\s*(table|fig(ure)?|scheme|box|supplementary)\b\.?\s*\w?\d", t, re.I)), i > refs, l["p"] == 0, runin, k + q - 1, len(pg[s]), nr]
        X.append((i, 0, l["t"], row(l["t"], l["st"], 0)))
        if l["lead"] and 3 <= len(key(l["lead"])) and len(l["lead"].split()) <= 14: X.append((i, 1, l["lead"], row(l["lead"], l["lst"], 1)))
    return X
def one(a):
    D, d = a
    try:
        if json.load(open(f"{D}/{d}/a.json")).get("is_historical_ocr"): return None
        T = truth(f"{D}/{d}/a.xml"); 
        if not T["paras"]: return None
        L = lines_of(f"{D}/{d}/a.pdf")
        if len(L) < 30: return None
        X = feats(L); want = collections.Counter(strip(h) for h, _ in T["headings"]); y = [0] * len(X); full = {i: n for n, (i, r, *_ ) in enumerate(X) if r == 0}
        for n, (i, r, t, _) in enumerate(X):
            if strip(t) in want: y[n] = 1
        for i in range(len(L) - 1):   # headings over two or three lines
            for k in (2, 3):
                if i + k <= len(L) and all(L[i+j]["st"] == L[i]["st"] for j in range(k)) and not y[full[i]] and strip(" ".join(L[i+j]["t"] for j in range(k))) in want:
                    for j in range(k): y[full[i+j]] = 1
        return dict(id=d, X=[x[3] for x in X], y=y, meta=[(i, r, t, L[i]["p"], L[i]["st"], L[i]["y0"], L[i]["x0"]) for i, r, t, _ in X], T=[h for h, _ in T["headings"]], depth=[k for _, k in T["headings"]], titles=[strip(x) for x in T["all_titles"]] + list(T["all_titles"]) + [key(T["title"])])
    except Exception as e: return ("ERR", d, repr(e)[:200])
if __name__ == "__main__":
    D, out = sys.argv[1:3]
    with Pool(4) as p: R = [r for r in p.imap_unordered(one, [(D, d) for d in sorted(os.listdir(D))], chunksize=4) if r]
    err = [r for r in R if isinstance(r, tuple)]; R = sorted((r for r in R if isinstance(r, dict)), key=lambda r: r["id"])
    pickle.dump(R, open(out, "wb")); print(len(R), "docs", sum(len(r["y"]) for r in R), "lines", sum(map(sum, (r["y"] for r in R))), "heading lines; errors", err[:3], len(F), len(R[0]["X"][0]))
