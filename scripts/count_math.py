import sys,pickle,collections,unicodedata; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import train_signs as t
S=Path('/tmp/htpd-work'); R=pickle.load(open(S/'data/new-learn.pkl','rb')); c=collections.Counter(); docs=collections.defaultdict(set); o=collections.Counter(); od=collections.defaultdict(set)
import re
net=pickle.load(open(S/'data/net-b-first.pkl','rb')); K=set(net.classes)
for n,(shapes,_) in enumerate(R):
    for s in shapes:
        if s.picture is None or not s.shown: continue
        if ord(s.shown)>=0x1D400 and ord(s.shown)<0x1D800: c[s.shown]+=1; docs[s.shown].add(n)
        elif t.one(s.shown) not in K: o[s.shown]+=1; od[s.shown].add(n)
print('math letters as truth:',sum(c.values()),'pictures in',len(set().union(*docs.values())) if docs else 0,'articles',c.most_common(30))
print('others by articles:',[(k,o[k],len(od[k])) for k in sorted(o,key=lambda k:(-len(od[k]),-o[k]))[:120]])
