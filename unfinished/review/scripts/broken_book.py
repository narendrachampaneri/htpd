# a book of N pages whose text font gives every character a private-use code
import sys, random, mkpdf
n, out = int(sys.argv[1]), sys.argv[2]
words = open('../src/docs/CONVERTER.md', encoding='utf-8').read().split()
f = mkpdf.Font('/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf', 'BROKEN+Serif', lambda g, u: chr(0xE000 + g))
rnd = random.Random(1); pages = []
for p in range(n):
    page = []
    for l in range(50):
        t = ''
        while len(t) < 75: t += rnd.choice(words)[:12] + ' '
        page.append((0, 9, 50, 780 - 14 * l, ''.join(c for c in t if ord(c) < 0x250)))
    pages.append(page)
mkpdf.build(out, [f], pages)
