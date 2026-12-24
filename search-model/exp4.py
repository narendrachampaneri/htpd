"""Free networks as judges: the natural questions whose answer is among the first 40 of the word search."""
import sys,json,glob,time,collections,random,torch
from passages import *; from bm import *; import bert
torch.set_num_threads(2); random.seed(2); out=collections.defaultdict(list); T=bert.tok('m/tiny4'); models={n:bert.load('m/'+n) for n in sys.argv[2:]}; tm=collections.Counter(); np_=0
for f in sorted(glob.glob('/home/user/htpd/model/train_questions/*.jsonl')):
    qs=[json.loads(l) for l in open(f) if l.strip()]; qs=[q for q in qs if q['kind']!=4]; random.shuffle(qs); qs=qs[:int(sys.argv[1])]; ps=passages(open_bundle(f"/home/user/htpd/eval/bundles/{qs[0]['bundle']}.htpd")); texts=[norm((p['head']+'\n' if p['head'] else '')+p['text']) for p in ps]; bm=BM([toks(p['text'])+toks(p['head'])+toks(p['path'].split(' > ')[-1]) for p in ps])
    for q in qs:
        g=gold(q,ps,texts); cand=[i for i,_ in bm.rank(toks(q['question']))[:40]]
        if not all(g) or not (g[0]&set(cand)): continue
        pairs=[(q['question'],ps[i]['path'].split(' > ')[-1]+'. '+(ps[i]['head']+' ' if ps[i]['head'] else '')+ps[i]['text']) for i in cand]; np_+=len(pairs); out['words'].append(min(cand.index(i)+1 for i in g[0] if i in cand))
        for n,m in models.items():
            t=time.time(); s=bert.score(m,T,pairs,bs=20); tm[n]+=time.time()-t; o=sorted(range(len(cand)),key=lambda j:-s[j]); out[n].append(min(o.index(cand.index(i))+1 for i in g[0] if i in cand))
for k,v in out.items(): print(f'{k:10} n {len(v)} '+'  '.join(f'top {n} {sum(x<=n for x in v)/len(v):.3f}' for n in (1,3,5,10,20)),' seconds',round(tm[k],1),'pairs',np_)
