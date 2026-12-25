"""The clean modules against the quick scripts."""
import sys,os,glob; os.environ['PM']='1'
S='/tmp/claude-0/s/757132536798/scratchpad/'; os.chdir(S+'nn'); sys.path[:0]=[S+'wt-clean',S+'wt-clean/reader',S+'nn']
import numpy as np, json
from model.search import candidates,passages,network,get_models,word_pieces
import common as old, bert as oldb, torch
torch.set_num_threads(1)
f=candidates.Finder(get_models.FINDER,np.load(S+'nn/potion8_128.npy')); t=get_models.first_table(128); print('table',np.abs(np.abs(t)-np.abs(f.table)).max())
qs=[json.loads(l) for l in open(S+'qa/train.jsonl')]; by={}
for q in qs: by.setdefault(q['doc'],[]).append(q['q'])
docs=sorted(by)[::23][:12]; n=m=swaps=0
for d in docs:
    o=old.Doc(S+f'qa/docs/{d}.htpd'); c=candidates.Document(S+f'qa/docs/{d}.htpd',f)
    a=[(p['sec'],p['path'],p['page'],p['head'],p['text']) for p in o.ps]; b=[(p.section,p.title,p.page,p.head,p.text) for p in c.passages]; assert a==b,d
    assert o.t==c.texts and all(x==[k for k in y if k!=100] for x,y in zip(o.f,c.pieces)) and o.w==[candidates.stems(p.text)+candidates.stems(p.head)+candidates.stems(p.title.split(' > ')[-1]) for p in c.passages]; n+=len(a)
    for q in (by[d][:6] if o.f==c.pieces else []): x,y=o.cand(q),c.candidates(q); assert set(x)==set(y); sw=[i for i,(u,v) in enumerate(zip(x,y)) if u!=v]; swaps+=len(sw); m+=1
print('documents',len(docs),'passages',n,'questions',m,'same candidates; places that differ (equal scores):',swaps)
J=network.Judge.open(get_models.JUDGE); T=word_pieces.WordPieces.of_judge(get_models.JUDGE); O=oldb.load('m/ce-l6h384'); O.cfg['h']=100
q=by[docs[0]][0]; ps=c.texts[:40]; x=oldb.score(O,oldb.tok('m/ce-l6h384'),[(q,p) for p in ps]); y=network.scores(J,T,q,ps); print('scores differ at most',max(abs(a-b) for a,b in zip(x,y)))
