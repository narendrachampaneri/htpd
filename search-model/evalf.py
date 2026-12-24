from common import *; from evalj import sets
ST=sets()
for name in sys.argv[1:]:
    W=None if name=='start' else np.load(name); R=collections.defaultdict(list)
    for nm,D,qs in ST:
        V=vec(FW if W is None else W,D.f); Q=vec(FW if W is None else W,[FT.ids(q['question']) for q in qs])
        for q,v in zip(qs,Q):
            if q['kind']==4: continue
            g=gold(q,D.ps,D.n)
            if not all(g): continue
            a=[i for i,_ in D.bm.rank(toks(q['question']))]; b=list(np.argsort(-(V@v)))
            for k in (20,100): R[f'{nm} vectors {k}'].append(bool(g[0]&set(b[:k]))); R[f'{nm} words {k}'].append(bool(g[0]&set(a[:k])))
            for k in (50,100): R[f'{nm} both {k}+{k}'].append(bool(g[0]&(set(a[:k])|set(b[:k]))))
    print(name,'  '.join(f'{k} {sum(v)/len(v):.3f}' for k,v in R.items()))
