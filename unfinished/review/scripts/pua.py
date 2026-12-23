# counts of characters without a meaning in converted files of one folder, against another one
import sys, glob, os
from collections import Counter
for d in sys.argv[1:]:
    c, files = Counter(), Counter()
    for f in glob.glob(d + '/*.htpd'):
        t = open(f, encoding='utf-8', errors='replace').read()
        i = t.find('# Conversion notes'); 
        k = Counter(ch for ch in t if 0xE000 <= ord(ch) <= 0xF8FF or 0x80 <= ord(ch) < 0xA0 or ord(ch) == 0xFFFD)
        c.update(k)
        for x in k: files[x] += 1
    print(d, sum(c.values()), [(f'{ord(a):04X}', n, files[a]) for a, n in c.most_common(40)])
