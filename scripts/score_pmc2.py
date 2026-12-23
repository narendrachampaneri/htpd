"""Score one tool's outputs against the publisher XML. usage: score_pmc.py DATA NAME FILE(a.htpd|x.md) [out.json]"""
import sys, os, json, re, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pmc_truth import truth, key, words, cellkey
from md_blocks import from_htpd, from_md
D, name, fn = sys.argv[1:4]
BACK = {"references","acknowledgments","acknowledgements","acknowledgment","acknowledgement","funding","abstract","keywords","conflictofinterest","conflictsofinterest","authorcontributions","dataavailability","supplementarymaterial","appendix","competinginterests","introduction","declarationofcompetinginterest","dataavailabilitystatement","abbreviations","publishersnote","conflictofintereststatement","ethicsstatement","supportinginformation","supplementaryinformation","ethicalapproval","disclosures","consent"}
def shingles(w, n=4): return {tuple(w[i:i+n]) for i in range(len(w)-n+1)}
S = collections.Counter(); per = {}
for d in sorted(os.listdir(D)):
    p = f"{D}/{d}"; meta = json.load(open(f"{p}/a.json"))
    if meta.get("is_historical_ocr") or not os.path.exists(f"{p}/{fn}"): continue
    T = truth(f"{p}/a.xml")
    if not T["paras"]: continue
    B = from_htpd(__import__("pathlib").Path(f"{p}/{fn}")) if fn.endswith(".htpd") else from_md(open(f"{p}/{fn}", encoding="utf-8").read())
    c = collections.Counter(docs=1)
    strip = lambda s: key(re.sub(r"^\s*(?:\d+(?:\.\d+)*\.?|[IVX]+\.|[A-Z]\.)\s+", "", s))
    # headings
    out_h = [strip(b[2]) for b in B if b[0] == "h"]; oh = collections.Counter(out_h)
    truth_h = [strip(h) for h, _ in T["headings"]]
    allt = {strip(x) for x in T["all_titles"]} | T["all_titles"] | BACK | {key(T["title"])}
    used = collections.Counter()
    misses = []
    for h, (raw, depth) in zip(truth_h, T["headings"]):
        c["h_truth"] += 1; c[f"h_truth_d{min(depth,3)}"] += 1
        if used[h] < oh[h]: used[h] += 1; c["h_found"] += 1; c[f"h_found_d{min(depth,3)}"] += 1
        else: misses.append(raw)
    extra = [b[2] for b in B if b[0] == "h" and strip(b[2]) not in allt and key(b[2]) not in allt and not any(len(t) > 12 and (t.startswith(strip(b[2])) or strip(b[2]).startswith(t)) and len(strip(b[2])) > 12 for t in allt)]
    c["h_out"] += len(out_h); c["h_extra"] += len(extra)
    # paragraphs
    blocks = [shingles(words(b[1])) for b in B if b[0] == "p"]
    every = set().union(*blocks) if blocks else set()
    every |= shingles(words(" ".join(" ".join(" ".join(r) for r in b[1]) if b[0] == "t" else (b[2] if b[0]=="h" else b[1]) for b in B)))
    idx = collections.defaultdict(list)
    for i, s in enumerate(blocks):
        for g in s: idx[g].append(i)
    split = []
    for para in T["paras"]:
        s = shingles(words(para)); 
        if not s: continue
        c["p_truth"] += 1
        cnt = collections.Counter(i for g in s for i in idx.get(g, ()))
        best = max(cnt.values(), default=0) / len(s); tot = len(s & every) / len(s)
        c["p_whole"] += best >= .85; c["p_words"] += len(s); c["p_words_found"] += len(s & every)
        if best < .85: split.append((round(best,2), round(tot,2), para[:90]))
        c["p_lost"] += tot < .5
    # tables
    rows = [[cellkey(x) for x in r] for b in B if b[0] == "t" for r in b[1]]
    byc = collections.defaultdict(set)
    for i, r in enumerate(rows):
        for x in r:
            if x: byc[x].add(i)
    # the rows in pairs, the pair that shares the most cells first (as tests/bench/articles.py does now)
    R = [collections.Counter(x for x in r if x) for r in rows]
    TT = [[w for w in (collections.Counter(x for x in (cellkey(y) for y in tr) if x) for tr in t["rows"]) if w.total() > 1] for t in T["tables"]]
    pairs = sorted((-(w & R[i]).total(), a, k, i) for a, t in enumerate(TT) for k, w in enumerate(t) for i in set().union(*(byc.get(x, ()) for x in w)))
    taken = set(); found = collections.Counter()
    for n, a, k, i in pairs:
        if (a, k) not in taken and i not in taken:
            taken |= {(a, k), i}; found[a] -= n; c["c_out"] += R[i].total(); c["r_exact"] += -n == TT[a][k].total() == R[i].total()
    for a, t in enumerate(TT):
        tn = sum(w.total() for w in t); tm = found[a]; c["t_truth"] += 1; c["c_truth"] += tn; c["c_found"] += tm; c["r_truth"] += len(t)
        c["t_good"] += tn > 0 and tm / tn >= .9; c["t_none"] += tn > 0 and tm / tn < .1; c["t_scored"] += tn > 0
    S.update(c); per[d] = dict(c, h_missing=misses, h_extra_list=extra, split=split)
r = lambda a, b: S[a] / S[b] if S[b] else 0
print(f"{name:16} docs {S['docs']:3} | headings recall {r('h_found','h_truth'):.3f} (d1 {r('h_found_d1','h_truth_d1'):.2f} d2 {r('h_found_d2','h_truth_d2'):.2f} d3+ {r('h_found_d3','h_truth_d3'):.2f}) false {r('h_extra','h_out'):.3f} of {S['h_out']} | paras whole {r('p_whole','p_truth'):.3f} words {r('p_words_found','p_words'):.3f} lost {r('p_lost','p_truth'):.3f} | cells {r('c_found','c_truth'):.3f} of {S['c_truth']} rows exact {r('r_exact','r_truth'):.3f} of {S['r_truth']}; tables >=90% {r('t_good','t_scored'):.3f}, not found {r('t_none','t_scored'):.3f} of {S['t_scored']}")
if len(sys.argv) > 4: json.dump({"total": S, "per": per}, open(sys.argv[4], "w"), indent=1)
