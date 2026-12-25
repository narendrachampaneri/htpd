import json,random,subprocess,sys
from collections import defaultdict
from pathlib import Path
random.seed(7); T=[json.loads(l) for l in open('../qa/train.jsonl')]; by=defaultdict(lambda:([],[]))
for t in T: by[t['doc']][0 if t.get('answerable',True) else 1].append(t)
docs=sorted(d for d,(y,n) in by.items() if n and (Path('../qa/docs_new')/f'{d}.htpd').exists()); random.shuffle(docs); out=[]
for d in docs[:130]:
    y,n=by[d]; ask=n+random.sample(y,min(len(y),len(n)))
    r=json.loads(subprocess.run(['build/htpd','ask',f'../qa/docs_new/{d}.htpd','--json','--tokens','1000','--gap','1000000','--',*[q['q'] for q in ask]],capture_output=True,text=True,check=True).stdout)
    for q,x in zip(ask,r['answers']): out.append(dict(doc=d,yes=q in y,style=q.get('style'),q=q['q'],scores=[p['score'] for p in x['passages']]))
json.dump(out,open('../nn/doubt.json','w')); print(len(out))
