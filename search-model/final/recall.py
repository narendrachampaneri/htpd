"""Is the right passage among the best 60/80/100/120 of the fused list? start table and trained finders, 374 natural and 178 other questions"""
import json,sys
from pathlib import Path
from collections import defaultdict
import numpy as np
from eval.questions import norm
from model.search.candidates import Document, Finder
from model.search.get_models import FINDER
N=Path('../nn')
sets={'nat374':(N/'nat374.jsonl',N/'ndocs'),'nat12':(N/'nat12.jsonl',Path('../qa/docs'))}
tables={k:np.load(N/f) for k,f in (('start','potion8_128.npy'),('f1','f1.npy'),('f3','f3.npy'))}
for name,(qs,docs) in sets.items():
    by=defaultdict(list)
    for l in open(qs):
        q=json.loads(l)
        if q['answerable']: by[q['doc']].append(q)
    got={k:defaultdict(list) for k in tables}
    for d,asked in by.items():
        base=None
        for k,t in tables.items():
            doc=Document(docs/f'{d}.htpd',Finder(FINDER,t)); 
            if base is None: base=[norm(p.text) for p in doc.passages]
            for q in asked:
                order=doc.candidates(q['q'])
                for n in (40,60,80,100,120,200):
                    some=[base[i] for i in order[:n]]
                    ok=all(any(norm(q[a]) in s for s in some) for a in ('a','a2') if q.get(a))
                    got[k][n].append(ok)
    for k in tables: print(name,k,{n:round(sum(v)/len(v),3) for n,v in got[k].items()},flush=True)
