import sys,os; os.environ['PM']='1'
S='/tmp/claude-0/s/757132536798/scratchpad/'; os.chdir(S+'nn'); sys.path[:0]=[S+'wt-clean',S+'wt-clean/reader',S+'nn']
import numpy as np, json
from model.search import candidates,get_models
import common as old
f=candidates.Finder(get_models.FINDER,np.load(S+'nn/potion8_128.npy')); names={v:k for k,v in f.pieces.number.items()}; print('piece 100 is',repr(names[100]),'piece 1',repr(names[1]))
qs=[json.loads(l) for l in open(S+'qa/train.jsonl')]; docs=sorted({q['doc'] for q in qs})[::23][:12]
for d in docs:
    o=old.Doc(S+f'qa/docs/{d}.htpd'); c=candidates.Document(S+f'qa/docs/{d}.htpd',f); w=[candidates.stems(p.text)+candidates.stems(p.head)+candidates.stems(p.title.split(' > ')[-1]) for p in c.passages]
    k=[i for i in range(len(o.f)) if o.f[i]!=c.pieces[i]]; print(d,'texts',o.t==c.texts,'pieces differ',len(k),'of',len(o.f),'stems',o.w==w)
    if k:
        a,b=o.f[k[0]],c.pieces[k[0]]; from collections import Counter; print('  only clean',[names[x] for x in (Counter(b)-Counter(a))],'only old',[names[x] for x in (Counter(a)-Counter(b))])
