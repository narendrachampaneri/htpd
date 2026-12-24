"""How hard are the questions for a word search? Place of the first right passage (BM25 as in nn/exp1.py). TRAIN questions and the 374 natural questions of the project only, never BLIND."""
import sys,glob; from common import *; import judge as J
def bm(i): ps=passages_of(i); return J.BM([J.toks(p['text'])+J.toks(p['head'])+J.toks(p['path'].split(' > ')[-1]) for p in ps])
def line(n,x): print(f"{n:22} {len(x):5}  first {sum(r==1 for r in x)/len(x):.2f}  in 5 {sum(r<=5 for r in x)/len(x):.2f}  in 20 {sum(r<=20 for r in x)/len(x):.2f}  in 100 {sum(r<=100 for r in x)/len(x):.2f}")
R=collections.defaultdict(list); by=collections.defaultdict(list)
for l in open(Q/'train.jsonl',encoding='utf-8'):
    d=json.loads(l)
    if d['answerable']: by[d['doc']].append(d)
for i,ds in by.items():
    b=bm(i)
    for d in ds: r=b.rank(J.toks(d['q']),100); k=min([r.index(x)+1 for x in d['p'] if x in r] or [999]); R['train '+d['style']].append(k); R['train source '+i[0]].append(k); R['train all'].append(k)
for f in sorted(glob.glob('/home/user/htpd/model/train_questions/*.jsonl')):
    qs=[json.loads(l) for l in open(f) if l.strip()]; i='c-'+qs[0]['bundle']; ps=passages_of(i); tx=[norm(full(p)) for p in ps]; b=bm(i)
    for q in qs:
        a=norm(q['answer'] if isinstance(q['answer'],str) else q['answer'][0]); g=[j for j,t in enumerate(tx) if a in t and ps[j]['sec'] in q['gold_sections']]
        if g: r=b.rank(J.toks(q['question']),100); R['natural 374'].append(min([r.index(x)+1 for x in g if x in r] or [999]))
for k in sorted(R): line(k,R[k])
