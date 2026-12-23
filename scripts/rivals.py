"""Which characters rival a sign: rivals.py TAG   for named pictures of each sign: mean likelihood of the sign, and the strongest others"""
import sys,pickle,collections,numpy as np; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import train_signs as t
S=Path('/tmp/htpd-work'); tag=sys.argv[1]; net=pickle.load(open(S/f'data/net-{tag}.pkl','rb')); g=collections.defaultdict(list)
for f in('learn','check'):
    for sh,_ in pickle.load(open(S/f'data/new-{f}.pkl','rb')):
        for s in sh:
            if s.picture is not None and s.shown and t.one(s.shown) in net.classes and (t.one(s.shown) in t.signs()): g[t.one(s.shown)].append(s.picture)
rows=[]
for c,p in g.items():
    P=net.likely(np.array(p)); i=net.classes.index(c); m=P.mean(0); o=[k for k in np.argsort(-m) if k!=i][:3]; rows.append((round(float((P[:,i]>=.8).mean()),2),c,len(p),round(float(m[i]),2),' '.join(f'{net.classes[k] or "other"} {m[k]:.2f}' for k in o)))
for r in sorted(rows)[:34]: print(*r,sep=' | ')
