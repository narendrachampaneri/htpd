"""Bars without a code (hyphen or minus?): what they are and what a network says.  no_code_bars.py TAG"""
import sys,pickle,subprocess,collections; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import signs_data as d, train_signs as t
S=Path('/tmp/htpd-work'); tag=sys.argv[1]
for f in('learn','check'):
    names=d.articles(f); q=[(names[n],s) for n,(sh,_) in enumerate(pickle.load(open(S/f'data/new-{f}.pkl','rb'))) for s in sh if s.picture is not None and not s.code]
    r=subprocess.run([S/f'dbg/readnet-{tag}'],input=''.join(f"0 {s.picture.tobytes().hex().upper()}\n" for _,s in q),capture_output=True,text=True).stdout.split('\n')
    c=collections.Counter()
    for (n,s),l in zip(q,r):
        g=int(l.split()[0],16); g=chr(g) if g else '-none-'
        if (s.shown or '?') in '-‐‑−–—' or g=='−': c[s.shown or '?',g,n,s.font[-20:]]+=1
    print(f,len(q)); [print('  is',k[0],'read',*k[1:],n) for k,n in sorted(c.items(),key=lambda z:(z[0][0],-z[1]))[:60]]
