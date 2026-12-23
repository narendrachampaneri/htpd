"""How sure are networks of one sign? one_sign.py SIGN TAG...   per article and font, on the learning and check articles"""
import sys,pickle,collections,numpy as np; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import signs_data as d, train_signs as t
S=Path('/tmp/htpd-work'); want=sys.argv[1]; nets={g:pickle.load(open(S/f'data/net-{g}.pkl','rb')) for g in sys.argv[2:]}
for f in('learn','check'):
    names=d.articles(f); g=collections.defaultdict(list)
    for n,(sh,_) in enumerate(pickle.load(open(S/f'data/new-{f}.pkl','rb'))):
        for s in sh:
            if s.picture is not None and s.shown and t.one(s.shown)==want: g[s.font.split('+')[-1][:22],'∅' if not s.code else s.code].append((names[n],s.picture))
    rows=[]
    for (font,code),q in g.items():
        x=np.array([p for _,p in q]); r=[f"{len({a for a,_ in q})} art {len(q)}"]
        for tag,net in nets.items():
            P=net.likely(x); m=P.mean(0); i=net.classes.index(want); o=[k for k in np.argsort(-m) if k!=i][:2]; r.append(f"{tag} {m[i]:.2f} ({' '.join(f'{net.classes[k] or chr(9633)} {m[k]:.2f}' for k in o)})")
        rows.append((P[:,i].mean(),font,code,r))
    print('==',f); [print(f"{a} {b} | {' | '.join(r)}") for _,a,b,r in sorted(rows,key=lambda z:z[0])[:16]]
