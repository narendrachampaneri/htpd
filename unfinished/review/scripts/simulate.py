# For each font: which headings of real documents would be changed when the heading is all that the font shows
import re, sys, glob
from collections import defaultdict
sheet = defaultdict(dict)
for line in open(sys.argv[1], encoding='utf-8'):
    parts = line.rstrip('\n').split(' ')
    font, code = parts[0], parts[3]
    if code == '0000': continue
    sign = parts[parts.index('SIGN') + 1] if 'SIGN' in parts else ''
    sheet[font][chr(int(code, 16))] = (sign, parts[-1] == 'letter')
heads = set()
for f in glob.glob('out-new/*.htpd'):
    for line in open(f, encoding='utf-8', errors='replace'):
        m = re.match(r'## \[S\d+\] (.*)', line)
        if m and re.fullmatch(r"[A-Za-z0-9 ,.:&'’\-–()/]+", m.group(1)): heads.add(m.group(1))
words = {w for h in heads for w in re.findall(r"[A-Za-z0-9'’\-]+", h)}
print(len(heads), 'headings', len(words), 'words')
total = 0
for font, chars in sorted(sheet.items()):
    def broken(text):
        used = [c for c in text if c in chars]
        if any(chars[c][1] for c in used) or len(set(used)) >= 20: return False
        return any(chars[c][0] for c in used)
    h = [x for x in heads if broken(x)]
    w = [x for x in words if broken(x)]
    l = [c for c in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefghijklmnopqrstuvwxyz' if broken(c)]
    clear = sum(chars[c][1] for c in chars)
    if h or w or l: print(font, 'clear letters', clear, '| headings', len(h), h[:4], '| words', len(w), w[:10], '| single', ''.join(l), '->', ''.join(chars[c][0] for c in l))
    elif clear < 25: print(font, 'clear letters', clear)
