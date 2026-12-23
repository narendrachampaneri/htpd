"""Fonts (per page) with a change: their letters/digits that stay or change.  font_votes.py PDF"""
import subprocess,sys,collections
S='/tmp/htpd-work'
out=subprocess.run([S+'/bin/judge_all',sys.argv[1]],capture_output=True,text=True).stdout.splitlines()
info={}; pages=collections.defaultdict(lambda:collections.defaultdict(set))
for l in out:
    f=l.split(' '); p,font,code=int(f[0]),f[1],int(f[2],16); pages[font][p].add(code)
    if f[3]=='new': info.setdefault((font,code),[]).append((chr(int(f[4],16)) if f[4]!='0' else '',float(f[5]),chr(int(f[6],16)),float(f[7]),chr(int(f[8],16)),float(f[9]),f[10]=='1'))
for font in pages:
    if not any(x[0] for (fo,c),v in info.items() if fo==font for x in v): continue
    if any(x[6] for (fo,c),v in info.items() if fo==font for x in v): print(font,'has a clear letter'); continue
    print('==',font,'pages',len(pages[font]),'most codes on a page',max(map(len,pages[font].values())))
    for (fo,c),v in sorted(info.items()):
        if fo==font: print('  ',repr(chr(c)),' | '.join(f"{x[0] or 'stays'} (can be it {x[1]:.3f}; {x[2]} {x[3]:.2f}, {x[4]} {x[5]:.2f})" for x in v))
