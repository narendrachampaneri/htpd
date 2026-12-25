import sys; from static0 import *
W=table(256,1e-3); n=0; got=collections.Counter(); size=collections.Counter()
evaluate(W,'x',show=False)
for f,(qs,ps,ids) in docs.items():
    P=vec(W,ids); Q=vec(W,[T.ids(q['question']) for q in qs])
    for (q,g,a),v in zip(cache[f],Q):
        if not all(g): continue
        n+=1; b=list(np.argsort(-(P@v))[:300])
        for k in ((60,0),(100,0),(200,0),(60,60),(100,60),(100,100),(150,150),(200,200)):
            u=set(a[:k[0]])|set(b[:k[1]]); got[k]+=bool(g[0]&u); size[k]+=len(u)
for k in size: print('words',k[0],'vectors',k[1],'candidates',round(size[k]/n),'holds the answer',round(got[k]/n,3))
