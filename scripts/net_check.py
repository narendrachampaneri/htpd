"""Research: judge a network.  net_check.py NET.npz DATA.pkl T1 T2 LIMIT [list]
A claim is changed when a sign has at least T1 and the claimed character (with those that look like it) at most T2, in fonts with fewer than LIMIT characters."""
import sys,collections,numpy as np
sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *
LOOK=[set(g) for g in ("lI|1ıi![]","O0oQ°","-−—_~","'’‘′`´,","\"”“″","·•.","S5s","Zz2","Cc(","Vv","Ww","Xx×χ","Uu","Kkκ","Pp","tτ","/","<‹","⟨<","⟩>",">›","νυv","wω",":;","*","Yyγ","fﬁﬂﬀ","9g","6b","nη","Φφ","Θθ","∈ε","βB")]
def alike(c): return {c}|set().union(*[g for g in LOOK if c in g])
def net_of(f):
    z=np.load(D+f)
    if 'w0' in z: from conv import Conv; return Conv([str(c) for c in z['classes']],[z[f'w{i}'] for i in range(8)])
    return Net([str(c) for c in z['classes']],[z[k] for k in 'abcd'])
def decide(net,q,p,T1,T2):
    """the new character or None"""
    i=int(p.argmax()); s=net.classes[i]
    if s not in SIGNS or p[i]<T1: return None
    if bad(q[2]): return s
    c=same(chr(q[2])); 
    if c==s or s in alike(c) or c not in net.index: return None
    return s if sum(p[net.index[k]] for k in alike(c) if k in net.index)<=T2 else None
if __name__=='__main__':
    net=net_of(sys.argv[1]); R=load(sys.argv[2]); T1,T2,L=float(sys.argv[3]),float(sys.argv[4]),int(sys.argv[5]); show=len(sys.argv)>6
    n=ok=0; res=collections.Counter(); chars=collections.Counter(); docs=collections.defaultdict(set); what=collections.defaultdict(collections.Counter); sign=collections.Counter()
    for name,g,xml in R:
        g=[q for q in g if q[5] is not None]
        if not g: continue
        P=net.predict(np.array([q[5] for q in g],np.float32)/255)
        for q,p in zip(g,P):
            v=verified(q[7]); 
            if v is not None:
                v=same(v); b=net.classes[int(p.argmax())]
                if v in net.index: n+=1; ok+=b==v or v in alike(b); 
                if v in SIGNS and v in net.index: sign[v,'n']+=1; sign[v,'ok']+=b==v
            if q[3]>=L: 
                continue
            c=None if bad(q[2]) else same(chr(q[2])); new=decide(net,q,p,T1,T2)
            wrong=v is not None and (c is None or c!=v and v not in alike(c))
            if new is None:
                if wrong and v in SIGNS: kind='missed'
                else: continue
            elif v is None: kind='changed, not checked'
            elif new==v or v in alike(new): kind='repaired'
            elif c==v or c is not None and v in alike(c): kind='DAMAGED'
            else: kind='wrong to wrong'
            res[kind]+=1; chars[kind]+=q[4]; docs[kind].add(name); what[kind][f"{'%X'%q[2] if c is None else chr(q[2])}→{new or '('+v+')'}"+('' if kind!='DAMAGED' and kind!='wrong to wrong' else f' (is {v}) {name} {q[1][-14:]} p={p.max():.3f} x{q[4]}')]+=q[4]
    print(f'{sys.argv[1]} on {len(R)} articles: right character {ok/n:.4f} of {n} pictures | T1={T1} T2={T2} fonts<{L}'); 
    for k in ('repaired','DAMAGED','wrong to wrong','missed','changed, not checked'): print(f'  {k}: {res[k]} pictures, {chars[k]} characters, {len(docs[k])} articles', what[k].most_common(60 if show else 12) if show or k in('DAMAGED','wrong to wrong') else '')
    low=sorted(((sign[c,'ok']/sign[c,'n'],c,sign[c,'n']) for c,k in sign if k=='n'))[:16]; print('  weakest signs:',[(c,f'{r:.2f} of {m}') for r,c,m in low])
