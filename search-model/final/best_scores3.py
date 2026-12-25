"""The best score of every development question, with the program itself: python best_scores.py MODEL.bin OUT.json"""
import json,subprocess,sys
from collections import defaultdict
sys.path.insert(0,'.'); sys.path.insert(0,'reader')
from pathlib import Path
from model.search.evaluate import read
sets={'natural':([Path('../nn/nat374.jsonl')],'../nn/ndocs_new'),'held':([Path('../nn/nat12.jsonl')],'../qa/docs_new'),'tuning':([Path('eval/questions/riscv-priv.jsonl'),Path('eval/questions/aaelf64.jsonl')],'eval/bundles')}
out=[]
for s,(files,docs) in sets.items():
    by=defaultdict(list)
    for q in read(files): by[q['doc']].append(q)
    for doc,qs in by.items():
        f=Path(docs)/f'{doc}.htpd'; f=f if f.exists() else Path(docs)/doc
        for a in range(0,len(qs),40):
            r=json.loads(subprocess.run(['../b2/htpd','ask',str(f),*[q['q'] for q in qs[a:a+40]],'--json','--tokens','3000','--model',sys.argv[1],*sys.argv[3:]],capture_output=True,text=True,check=True).stdout)
            for q,x in zip(qs[a:a+40],r['answers']): out.append(dict(set=s,doc=doc,yes=bool(q['answerable']),best=max(p['score'] for p in x['passages']) if x['passages'] else -99,q=q['q'],a=[q.get('a'),q.get('a2')],text=' '.join(p['text'] for p in x['passages'])))
json.dump(out,open(sys.argv[2],'w')); print(len(out))
