# what changed between two folders of converted files, character by character
import sys, glob, os, difflib
from collections import Counter, defaultdict
old, new = sys.argv[1:3]
total, where = Counter(), defaultdict(set)
for f in sorted(glob.glob(new + '/*.htpd')):
    n = os.path.basename(f)
    a = open(f'{old}/{n}', encoding='utf-8', errors='replace').read(); b = open(f, encoding='utf-8', errors='replace').read()
    # only the body: after the notes
    body = lambda t: t[t.find('\n## [S1]'):]
    la, lb = body(a).split('\n'), body(b).split('\n')
    if la == lb: continue
    sm = difflib.SequenceMatcher(None, la, lb, autojunk=False)
    for op, i1, i2, j1, j2 in sm.get_opcodes():
        if op == 'equal': continue
        x, y = '\n'.join(la[i1:i2]), '\n'.join(lb[j1:j2])
        if len(x) * len(y) > 4e8: continue
        cm = difflib.SequenceMatcher(None, x, y, autojunk=False)
        for o, p1, p2, q1, q2 in cm.get_opcodes():
            if o == 'equal': continue
            key = (x[p1:p2], y[q1:q2])
            total[key] += 1; where[key].add(n.split('.')[0])
show = lambda s: ''.join(f'<{ord(c):X}>' if ord(c) < 32 or 0x7F <= ord(c) < 0xA0 or 0xE000 <= ord(c) <= 0xF8FF else c for c in s)
for (x, y), k in total.most_common(int(sys.argv[3]) if len(sys.argv) > 3 else 80):
    if len(x) < 12 and len(y) < 12: print(k, len(where[x, y]), repr(show(x)), '->', repr(show(y)), sorted(where[x, y])[:3])
