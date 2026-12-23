import sys,pickle,collections,numpy as np; S='/tmp/htpd-work/'; sys.path.insert(0,'/home/user/htpd'); sys.path.insert(0,S+'scripts')
from model import train_signs as t
old=pickle.load(open(S+'data/fonts-learn.pkl','rb')); print('old fonts file:',type(old),len(old),'first',str(old[0])[:60])
co=collections.Counter(t.one(c) for c,_ in old); new=pickle.load(open(S+'data/new-fonts.pkl','rb')); cn=collections.Counter(t.one(s.shown) for sh in new for s in sh if s.picture is not None)
print('old',sum(co.values()),'of',len(co),'characters; new',sum(cn.values()),'of',len(cn))
for c in '≈αβγδεχκθ−±≤≥≠→′•(=aeozxAO0':
    print(c,co[t.one(c)],cn[t.one(c)],end=' | ')
print()
