import subprocess, sys, mkpdf
src, pdf = sys.argv[1], sys.argv[2]
f = mkpdf.Font(src, 'X')
chars = [chr(c) for c in sorted(f.cmap) if c > 0xE000][:2200]
names = [f.cmap[ord(c)] for c in chars]
mkpdf.build(pdf, [f], [[(0, 14, 60, 60, c)] for c in chars], (200, 200))
lines = subprocess.run(['../probe', pdf], capture_output=True, text=True).stdout.split('\n')
out, hits, letters = {}, 0, 0
for l in lines:
    if not l: continue
    p = int(l.split(' ')[0])
    letters += l.endswith('letter')
    if 'SIGN' in l: out.setdefault(l.split('SIGN ')[1][0], []).append(f'{names[p]}'); hits += 1
print(src.split('/')[-1], len(chars), 'icons;', hits, 'read as a sign,', letters, 'as a clear letter')
for s, v in sorted(out.items(), key=lambda x: -len(x[1])): print('  ', s, len(v), ' '.join(v[:16]))
