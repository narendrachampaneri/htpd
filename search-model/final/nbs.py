"""Scores of a judge for the best 200 candidates of every natural and tuning question, kept on disk (nbs_NAME.pkl)."""
import sys,pickle,time,torch; from common import *; import bert; from evalj import load,sets
torch.set_num_threads(int(sys.argv[2])); M=load(sys.argv[1]); T=bert.tok('m/ce-l2h128'); K=int(sys.argv[3]); out=[]; t0=time.time()
for nm,D,qs in sets():
    d=dict(name=nm,size=[count_tokens(p['text']) for p in D.ps],head=[count_tokens(p['head']) for p in D.ps],path=[p['path'] for p in D.ps],n=D.n,kind=[p.get('kind') for p in D.ps],q=[])
    for q in qs:
        c=D.cand(q['question'],100)[:K]; s=bert.score(M,T,[(q['question'],D.t[i]) for i in c])
        an=[norm(x) for x in (q['answer'] if isinstance(q['answer'],list) else [q['answer']])] if q['kind']!=4 else None
        d['q'].append(dict(q=q['question'],kind=q['kind'],an=an,c=c,s=[float(x) for x in s],g=gold(q,D.ps,D.n) if an else None))
    out.append(d); print(nm,len(qs),round(time.time()-t0),flush=True)
pickle.dump(out,open(f'nbs_{sys.argv[4]}.pkl','wb'))
