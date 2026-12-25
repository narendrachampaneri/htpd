import sys,json,struct,numpy as np; from static0 import *
def st(path):
    b=open(path,'rb').read(); n=struct.unpack('<Q',b[:8])[0]; h=json.loads(b[8:8+n]); o={}
    for k,v in h.items():
        if k=='__metadata__': continue
        a,z=v['data_offsets']; o[k]=np.frombuffer(b[8+n+a:8+n+z],{'F32':np.float32,'F16':np.float16,'I64':np.int64,'I32':np.int32,'F64':np.float64,'I8':np.int8}[v['dtype']]).reshape(v['shape'])
    return o
class T2(Tok):
    def __init__(s,f):
        j=json.load(open(f+'/tokenizer.json')); s.v=j['model']['vocab']; s.c={}; s.unk=s.v.get('[UNK]'); s.info=(j['model']['type'],len(s.v),j['normalizer'])
    def piece(s,w):
        r=super().piece(w); return [] if r==[100] else r
for name in sys.argv[1:]:
    T=T2('m/'+name); o=st(f'm/{name}/model.safetensors'); print(name,T.info,{k:(v.shape,str(v.dtype)) for k,v in o.items()}); W=o['embeddings'].astype(np.float32)
    if 'weights' in o: W=W*o['weights'].astype(np.float32)[:,None] if len(W)==len(o['weights']) else W
    import static0; static0.T=T
    for f,(qs,ps,ids) in list(docs.items()): docs[f]=(qs,ps,[T.ids(p['path'].split(' > ')[-1]+'. '+p['head']+' '+p['text']) for p in ps])
    evaluate(W,name,show='all' if name==sys.argv[1] else True)
    n=0; got=collections.Counter(); size=collections.Counter()
    for f,(qs,ps,ids) in docs.items():
        P=vec(W,ids); Q=vec(W,[T.ids(q['question']) for q in qs])
        for (q,g,a),v in zip(cache[f],Q):
            if not all(g): continue
            n+=1; b=list(np.argsort(-(P@v))[:300])
            for k in ((60,60),(100,100),(150,150)): u=set(a[:k[0]])|set(b[:k[1]]); got[k]+=bool(g[0]&u); size[k]+=len(u)
    print('   union:',[(k,round(size[k]/n),round(got[k]/n,3)) for k in size])
