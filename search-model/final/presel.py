"""Which cheap way keeps the right passage among the N that the large network reads?"""
import torch; from evalj import *
torch.set_num_threads(2); ST=sets(); T=bert.tok('m/ce-l2h128'); M=load('m/ce-l2h128'); W=np.load(sys.argv[1]) if len(sys.argv)>1 else None; R=collections.defaultdict(list)
for nm,D,qs in ST:
    if W is not None: V=vec(W,D.f)
    for q in qs[::2]:
        if q['kind']==4: continue
        g=gold(q,D.ps,D.n)
        if not all(g): continue
        a=[i for i,_ in D.bm.rank(toks(q['question']))[:100]]; v=vec(FW if W is None else W,[FT.ids(q['question'])])[0]; b=[int(i) for i in np.argsort(-((D.V if W is None else V)@v))[:100]]; r={}
        for l in (a,b):
            for n,i in enumerate(l): r[i]=r.get(i,0)+1/(30+n)
        c=sorted(r,key=lambda i:-r[i]); s=bert.score(M,T,[(q['question'],D.t[i]) for i in c]); o=[c[j] for j in sorted(range(len(c)),key=lambda j:-s[j])]; rs={i:n for n,i in enumerate(o)}; m=sorted(c,key=lambda i:-(1/(30+c.index(i))+1/(30+rs[i])))
        for N in (40,60,80,100,200):
            for k,l in (('order of the finder',c),('tiny network',o),('both',m)): R[(nm,N,k)].append(bool(g[0]&set(l[:N])))
for nm in ('natural','tuning'):
    for k in ('order of the finder','tiny network','both'): print(nm,k,'  '.join(f'{N}: {sum(R[(nm,N,k)])/len(R[(nm,N,k)]):.3f}' for N in (40,60,80,100,200)))
