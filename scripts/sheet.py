import pickle, numpy as np, unicodedata
from PIL import Image, ImageDraw, ImageFont
D = "/tmp/htpd-work/data/"
te = dict(pickle.load(open(D+"glyphs-test.pkl","rb"))); prop = pickle.load(open(D+"glyph-proposals.pkl","rb"))
want = [("PMC7367817.1","−"),("PMC9789962.1","−"),("PMC11007117.1","′"),("PMC6675320.1","→"),("PMC6783110.1","−"),("PMC7004911.1","×"),("PMC6573468.1","−"),("PMC7367817.1","√"),("PMC7523682.1","−"),("PMC9600605.1","→"),
        ("PMC7592960.1","±"),("PMC6877292.1","μ"),("PMC6408609.1","°"),("PMC9789962.1","′"),("PMC11790177.1","∈"),("PMC7004911.1","μ"),("PMC9870799.1","†"),("PMC7523682.1","Σ")]
f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 15); cells = []
for d, b in want:
    ps = [p for p in prop if p[0] == d and p[4] == b and p[5] >= .95 and p[7] <= .02]
    for p in ps[:3]:
        for (k, im, n) in te[d]:
            if k == (p[1], p[2], p[3]): cells.append((im, f"{d[3:-2]}", f"claims {chr(p[3]) if p[3] >= 32 and p[3] != 0xFFFD else 'U+%04X' % p[3]} -> {b}", f"x{p[6]}  p={p[5]:.2f}"))
W = 8; H = (len(cells) + W - 1) // W; sh = Image.new("L", (W * 160, H * 200), 255); dr = ImageDraw.Draw(sh)
for i, (im, a, b, c) in enumerate(cells):
    x, y = i % W * 160, i // W * 200; sh.paste(Image.fromarray(255 - im).resize((120, 120), Image.NEAREST), (x + 18, y + 4)); dr.rectangle((x+18, y+4, x+138, y+124), outline=160)
    for j, s in enumerate((a, b, c)): dr.text((x + 12, y + 128 + 20 * j), s, font=f, fill=0)
sh.save(D + "../sheet.png"); print(len(cells), sh.size)
