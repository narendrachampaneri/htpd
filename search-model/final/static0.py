"""Word pieces -> vectors: the knowledge of MiniLM pressed into one table (no network at run time). First without any training."""
import sys,json,glob,collections,numpy as np,time,os
from passages import *; from bm import *; from wp import Tok
D='/tmp/claude-0/s/757132536798/scratchpad/minilm/onnx'; T=Tok(D); V=len(T.v)
if not os.path.exists('tok_minilm.npy'):
    import onnxruntime as ort
    so=ort.SessionOptions(); so.intra_op_num_threads=3; s=ort.InferenceSession(D+'/model.onnx',so,providers=['CPUExecutionProvider']); E=np.zeros((V,384),np.float32)
    for i in range(0,V,512):
        a=np.array([[101,j,102] for j in range(i,min(V,i+512))],np.int64); h=s.run(None,{'input_ids':a,'attention_mask':np.ones_like(a),'token_type_ids':np.zeros_like(a)})[0]; E[i:i+512]=h.mean(1)
    np.save('tok_minilm.npy',E)
E=np.load('tok_minilm.npy'); docs={}; cnt=np.ones(V)
for f in sorted(glob.glob('/home/user/htpd/model/train_questions/*.jsonl')):
    qs=[json.loads(l) for l in open(f) if l.strip()]; qs=[q for q in qs if q['kind']!=4]; ps=passages(open_bundle(f"/home/user/htpd/eval/bundles/{qs[0]['bundle']}.htpd"))
    ids=[T.ids(p['path'].split(' > ')[-1]+'. '+p['head']+' '+p['text']) for p in ps]; docs[f]=(qs,ps,ids)
    for x in ids: np.add.at(cnt,x,1)
p=cnt/cnt.sum()
def table(dim,a): 
    X=E-E[1000:].mean(0); U,S,W=np.linalg.svd(X[1000:],full_matrices=False); Y=X@W[:dim].T; return Y*(a/(a+p))[:,None]
def vec(W,ids): v=np.stack([W[x].sum(0) if len(x) else np.zeros(W.shape[1]) for x in ids]); return v/(np.linalg.norm(v,axis=1,keepdims=True)+1e-9)
def evaluate(W,name,k0=30,show=True):
    R=collections.defaultdict(list)
    for f,(qs,ps,ids) in docs.items():
        if f not in cache:
            texts=[norm((p['head']+'\n' if p['head'] else '')+p['text']) for p in ps]; bm=BM([toks(p['text'])+toks(p['head'])+toks(p['path'].split(' > ')[-1]) for p in ps]); cache[f]=[(q,gold(q,ps,texts),[i for i,_ in bm.rank(toks(q['question']))]) for q in qs]
        P=vec(W,ids); Q=vec(W,[T.ids(q['question']) for q in qs])
        for (q,g,a),v in zip(cache[f],Q):
            if not all(g): continue
            b=list(np.argsort(-(P@v))[:400]); rk={}
            for l in (a,b):
                for n,i in enumerate(l[:300]): rk[i]=rk.get(i,0)+1/(k0+n)
            c=sorted(rk,key=lambda i:-rk[i])
            for nm,l in (('words',a),(name,b),('both '+name,c)): R[nm].append(min([l.index(i)+1 for i in g[0] if i in l] or [9999]))
    if show:
        for k,v in R.items():
            if k!='words' or show=='all': print(f'{k:22} n {len(v)} '+'  '.join(f'top {n} {sum(x<=n for x in v)/len(v):.3f}' for n in (1,5,10,20,40,60,100)))
    return R
cache={}
if __name__=='__main__':
    t=time.time()
    for dim in (64,128,256,384):
        for a in (1e-4,1e-3): evaluate(table(dim,a),f'{dim} {a}',show='all' if (dim,a)==(64,1e-4) else True)
    print(round(time.time()-t),'s')
