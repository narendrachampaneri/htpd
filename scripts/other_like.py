"""Which printed characters of the class "other" does a trained network take for a sign? other_like.py TAG"""
import sys,pickle,collections,numpy as np,unicodedata; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import train_signs as t
S=Path('/tmp/htpd-work'); tag=sys.argv[1]; net=pickle.load(open(S/f'data/net-{tag}.pkl','rb'))
F=pickle.load(open(S/'data/new-fonts.pkl','rb')); K={t.one(c) for c in t.signs()}|(set(sys.argv[2]) if len(sys.argv)>2 else set())
by=collections.defaultdict(list)
for shapes in F:
    for s in shapes:
        if s.picture is not None and t.one(s.shown) not in net.classes: by[t.one(s.shown)].append(s.picture)
print(len(by),'other characters,',sum(map(len,by.values())),'pictures')
idx=[i for i,c in enumerate(net.classes) if c in K]; rows=[]
for c,p in by.items():
    P=net.likely(np.array(p)); m=P[:,idx].mean(0); k=int(np.argmax(m)); rows.append((float((P[:,idx].max(1)>=.3).mean()),float(m[k]),c,net.classes[idx[k]],len(p),float(P[:,-1].mean())))
rows.sort(reverse=True)
for r in rows[:90]: print(f'{r[2]} U+{ord(r[2]):04X} like {r[3]}: {r[0]:.2f} of {r[4]} (mean {r[1]:.2f}, other {r[5]:.2f})',end=' ; ')
print()
