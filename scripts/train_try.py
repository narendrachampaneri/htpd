"""train_try.py TAG [more=SIGNS] [other=N] [rounds=2]: the recipe on the stored data -> data/net-TAG.cpp, data/net-TAG.pkl"""
import sys,pickle,time,collections; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; import numpy as np
from model import signs_data as d, train_signs as t
S=Path('/tmp/htpd-work'); tag=sys.argv[1]; o=dict(a.split('=',1) for a in sys.argv[2:])
base=t.signs(); t.signs=lambda: base|set(o.get('more',''))
A=pickle.load(open(S/'data/new-learn.pkl','rb')); F=pickle.load(open(S/'data/new-fonts.pkl','rb')); net=None
for r in range(int(o.get('rounds',2))):
    first=S/f'data/net-{tag}-first.pkl'
    if r==0 and first.exists(): net=pickle.load(open(first,'rb')); print(tag,'first round was done',flush=True); continue
    s=time.time(); x,y,classes=t.examples(A,F,net); n=np.bincount(y); print(tag,len(classes)-1,'classes',len(x),'pictures',time.time()-s,'s; other',n[-1],flush=True)
    if r==0: print(''.join(classes),'| fewest:',[(classes[i],int(n[i])) for i in np.argsort(n)[:30]],flush=True)
    s=time.time(); net=t.train(x,y,classes,int(o.get('seed',0))); print(tag,'trained',round(time.time()-s),'s; right on the examples',float((net.likely(x[::9]).argmax(1)==y[::9]).mean()),flush=True)
    (S/f'data/net-{tag}{"" if r else "-first"}.cpp').write_text(t.exported(net),encoding='utf-8'); pickle.dump(net,open(S/f'data/net-{tag}{"" if r else "-first"}.pkl','wb'))
