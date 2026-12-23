import pickle, numpy as np, unicodedata
from PIL import Image, ImageDraw, ImageFont
D = "/tmp/htpd-work/data/"; SYM = set("μ±°×αβγδεζηθικλνξπρστφχψωΓΔΘΛΣΦΨΩ≥≤→←↑↓−√∞≈≠∂∫∈∑·†‡§¶®©™′″")
te = dict(pickle.load(open(D+"glyphs-test.pkl","rb"))); prop = pickle.load(open(D+"glyph-proposals.pkl","rb")); f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 14); cells = []; seen = set()
for d, fo, g, u, b, p, k, pa in sorted(prop, key=lambda r: (r[4], r[0])):
    if p < .95 or pa > .02 or b not in SYM or unicodedata.normalize("NFKC", chr(u)) == b or (d, u, b) in seen: continue
    seen.add((d, u, b)); im = next(i for (kk, i, n) in te[d] if kk == (fo, g, u)); c = chr(u) if u >= 32 and not 0xE000 <= u <= 0xF8FF and u != 0xFFFD else "?"
    cells.append((im, d[3:-2], f"'{c}' -> {b}"))
W = 12; H = (len(cells)+W-1)//W; sh = Image.new("L", (W*106, H*138), 255); dr = ImageDraw.Draw(sh)
for i, (im, a, b) in enumerate(cells):
    x, y = i % W*106, i//W*138; sh.paste(Image.fromarray(255-im).resize((92, 92), Image.NEAREST), (x+7, y+3)); dr.rectangle((x+7, y+3, x+99, y+95), outline=170); dr.text((x+7, y+98), a, font=f, fill=90); dr.text((x+7, y+115), b, font=f, fill=0)
sh.save(D+"../sheet2.png"); print(len(cells), sh.size)
