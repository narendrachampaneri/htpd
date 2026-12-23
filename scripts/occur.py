import sys,pickle,collections; S='/tmp/htpd-work/'; sys.path.insert(0,'/home/user/htpd')
from model import train_signs as t
R=pickle.load(open(S+'data/new-learn.pkl','rb')); occ=collections.Counter()
for _,text in R: occ.update({t.one(c) for c in text})
F=pickle.load(open(S+'data/new-fonts.pkl','rb')); pic=collections.Counter(t.one(s.shown) for sh in F for s in sh if s.picture is not None)
import pickle as P; net=P.load(open(S+'data/net-a2.pkl','rb')); cl=set(net.classes); other={c:n for c,n in pic.items() if c not in cl}
print('printed',len(pic),'classes',len(cl),'other',len(other),'pictures of other',sum(other.values()))
for lo in (0,1,2,3,5): k=[c for c in other if occ[c]>=lo]; print('other characters in at least',lo,'articles:',len(k),'pictures',sum(min(60,other[c]) for c in k))
print('in 2 or more:',''.join(sorted((c for c in other if occ[c]>=2),key=lambda c:-occ[c])))
print('not in 2:',''.join(sorted(c for c in other if occ[c]<2)))
old=pickle.load(open(S+'data/fonts-learn.pkl','rb')); co=collections.Counter(t.one(c) for c,_ in old); print('old list, now other:',''.join(sorted(c for c in co if c not in cl)),sum(co[c] for c in co if c not in cl))
