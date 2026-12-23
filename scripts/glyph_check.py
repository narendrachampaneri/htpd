"""Do the shape reader's corrections agree with the publisher's text? For a proposal "a is really b" (k times) count how many b the XML has and the converter's text lacks."""
import pickle, collections, re, html, sys, os
D = "/tmp/htpd-work/data/"; prop = pickle.load(open(D + "glyph-proposals.pkl", "rb")); TH = float(sys.argv[1]) if len(sys.argv) > 1 else .95
SAME = {c: g for g in ("μµ", "°º˚∘", "·∙⋅•", "~∼˜", "Δ∆", "ΩΩ", "Σ∑", "βß", "εɛ", "φϕ", "-‐‑–−—", "×✕") for c in g}
def text(d):
    x = open(f"{D}pmc/{d}/a.xml", encoding="utf-8").read(); x = re.sub(r"<tex-math.*?</tex-math>", " ", x, flags=re.S); t = open(f"{D}pmc/{d}/fast.htpd", encoding="utf-8", errors="replace").read()
    return html.unescape(re.sub(r"<[^>]+>", " ", x)), t
SYM = set("μ±°×αβγδεζηθικλνξπρστφχψωΓΔΘΛΣΦΨΩ≥≤→←↑↓−√∞≈≠∂∫∈∑·†‡§¶®©™′″")
T = {}; A = collections.defaultdict(lambda: [0, 0., 0])
for d, f, g, u, b, p, k, pa in prop:
    if p >= TH and pa <= .02 and b in SYM: v = A[d, u, b]; v[0] += k; v[1] = max(v[1], p); v[2] += 1
res = collections.Counter(); rows = []
for (d, u, b), (k, p, n) in A.items():
    if d not in T: T[d] = text(d)
    x, t = T[d]; al = SAME.get(b, b); nx = sum(x.count(c) for c in al); nt = sum(t.count(c) for c in al); miss = nx - nt
    v = "RIGHT" if miss >= .5 * k and miss > 0 else ("unclear" if nx > 0 and miss > 0 else "false alarm"); res[v] += 1; res[v + " chars"] += k; rows.append((v, d, repr(chr(u)), b, k, round(p, 3), nx, nt))
print(f"confidence >= {TH}: proposals for symbols", dict(res)); print("docs with a RIGHT one:", len({r[1] for r in rows if r[0] == "RIGHT"}), " docs with a false alarm:", len({r[1] for r in rows if r[0] == "false alarm"}))
if len(sys.argv) > 2:
    for r in sorted(rows, key=lambda r: (r[0], -r[4])): print("  %-11s %-14s claims %-9s looks like %s  %4d times  p=%.3f   publisher has %d, output has %d" % r)
