"""Wrong codes that a network leaves: how likely it finds the right sign and the claimed character.  why_left.py DATA TAG... (net-TAG.pkl)"""
import sys,pickle,collections,numpy as np; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import signs_data as d, train_signs as t
S=Path('/tmp/htpd-work'); f=sys.argv[1]; tags=sys.argv[2:]; names=d.articles(f); R=pickle.load(open(S/f'data/new-{f}.pkl','rb')); can={t.one(c) for c in t.signs()}; J=[]
for n,(sh,_) in enumerate(R):
    codes=collections.Counter(a for a,_ in {(s.font,s.code) for s in sh})
    J+=[(names[n],s) for s in sh if s.picture is not None and s.code and s.shown and codes[s.font]<20 and not 0xD800<=ord(s.code)<=0xDFFF and t.one(s.code)!=t.one(s.shown) and t.one(s.shown) in can]
X=np.array([s.picture for _,s in J]); P={}
for g in tags:
    net=pickle.load(open(S/f'data/net-{g}.pkl','rb')); L=net.likely(X); P[g]=(net.classes,L)
rows=collections.defaultdict(list)
for i,(n,s) in enumerate(J):
    line=[]; bad=False
    for g in tags:
        c,L=P[g]; p=L[i]; k=t.one(s.shown); a=t.one(s.code); ps=p[c.index(k)] if k in c else 0; pc=p[c.index(a)] if a in c else 0; j=int(p.argmax()); line.append(f"{g}: {ps:.2f} claimed {pc:.3f} most {c[j] or 'other'} {p[j]:.2f}"); bad|=ps<.8 or pc>.02
    if bad: rows[s.code+' is '+s.shown].append(f"{n} {s.font[-16:]} | "+' | '.join(line))
for k,v in sorted(rows.items(),key=lambda z:-len(z[1])): print(k,len(v)); [print('    ',x) for x in v[:1]]
