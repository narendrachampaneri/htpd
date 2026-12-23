"""How many of the publisher's symbols would survive if the confident corrections were applied?  Claims that are the same symbol in another code (math italic mu) are not counted as errors."""
import pickle, collections, unicodedata, sys, os
sys.argv = ["x"]; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import io, contextlib
with contextlib.redirect_stdout(io.StringIO()): import glyph_check as G
D = G.D; EQ = {"°": "°º˚∘", "μ": "μµ", "±": "±", "≥": "≥⩾≧", "≤": "≤⩽≦", "×": "×✕⨯✖", "α": "αɑ", "β": "βß", "γ": "γ", "σ": "σ", "Δ": "Δ∆", "′": "′"}
te = [d for d, _ in pickle.load(open(D + "glyphs-test.pkl", "rb"))]
nf = lambda s: "".join(unicodedata.normalize("NFKC", c) if 0x1D400 <= ord(c) <= 0x1D7FF else c for c in s)
txt = {d: tuple(map(nf, G.text(d))) for d in te if os.path.exists(f"{D}pmc/{d}/fast.htpd")}
for th in (.9, .95, .98):
    add = collections.Counter(); wrong = collections.Counter()
    for d, f, g, u, b, p, k, pa in G.prop:
        if p >= th and pa <= .02 and b in G.SYM and unicodedata.normalize("NFKC", chr(u)) not in (b, EQ.get(b, b)): add[d, b] += k
    xml = out = fixed = 0; per = {}; docs = set(); conf = unconf = 0; cc = uc = 0
    for d, (x, t) in txt.items():
        for s, al in EQ.items():
            a = sum(x.count(c) for c in al); o = sum(t.count(c) for c in al); g = min(a, o); h = min(a, o + add[d, s]); xml += a; out += g; fixed += h
            q = per.setdefault(s, [0, 0, 0]); q[0] += a; q[1] += g; q[2] += h
    for (d, b), k in add.items():
        x, t = txt[d]; al = G.SAME.get(b, b); m = sum(x.count(c) for c in al) - sum(t.count(c) for c in al)
        if m >= .5 * k and m > 0: conf += 1; cc += k; docs.add(d)
        else: unconf += 1; uc += k
    print(f"confidence {th}: symbols lost today {xml-out} of {xml}; still lost after correction {xml-fixed}  ({(fixed-out)/max(1,xml-out):.0%} repaired); confirmed {conf} ({cc} chars) in {len(docs)} of {len(txt)} docs, not confirmed {unconf} ({uc} chars)")
    if th == .95: print("   ", {s: f"{q[1]}->{q[2]} of {q[0]}" for s, q in per.items()})
