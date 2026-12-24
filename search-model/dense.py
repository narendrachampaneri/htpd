"""Search by meaning with the free MiniLM model (ONNX), only to see how many right passages it finds that word search misses."""
import sys,json,glob,collections,numpy as np,onnxruntime as ort,time
sys.path.insert(0,'/tmp/claude-0/s/757132536798/scratchpad/nn'); from passages import *; from bm import *
from wp import Tok
so=ort.SessionOptions(); so.intra_op_num_threads=3; s=ort.InferenceSession('/tmp/claude-0/s/757132536798/scratchpad/minilm/onnx/model.onnx',so,providers=['CPUExecutionProvider']); T=Tok('/tmp/claude-0/s/757132536798/scratchpad/minilm/onnx')
def emb(ts,bs=64):
    o=sorted(range(len(ts)),key=lambda i:len(ts[i])); E=np.zeros((len(ts),384),np.float32)
    for i in range(0,len(o),bs):
        b=o[i:i+bs]; x=[[101]+T.ids(ts[j])[:126]+[102] for j in b]; L=max(map(len,x)); a=np.zeros((len(b),L),np.int64); m=np.zeros_like(a)
        for k,r in enumerate(x): a[k,:len(r)]=r; m[k,:len(r)]=1
        h=s.run(None,{'input_ids':a,'attention_mask':m,'token_type_ids':np.zeros_like(a)})[0]; v=(h*m[...,None]).sum(1)/m.sum(1)[:,None]; E[b]=v/np.linalg.norm(v,axis=1,keepdims=True)
    return E
R=collections.defaultdict(list); t=time.time()
for f in sorted(glob.glob('/home/user/htpd/model/train_questions/*.jsonl')):
    qs=[json.loads(l) for l in open(f) if l.strip()]; qs=[q for q in qs if q['kind']!=4]; ps=passages(open_bundle(f"/home/user/htpd/eval/bundles/{qs[0]['bundle']}.htpd"))
    if len(ps)>3500: continue
    texts=[norm((p['head']+'\n' if p['head'] else '')+p['text']) for p in ps]; bm=BM([toks(p['text'])+toks(p['head'])+toks(p['path'].split(' > ')[-1]) for p in ps]); E=emb([p['path'].split(' > ')[-1]+'. '+p['head']+' '+p['text'] for p in ps]); Q=emb([q['question'] for q in qs])
    for q,v in zip(qs,Q):
        g=gold(q,ps,texts)
        if not all(g): continue
        a=[i for i,_ in bm.rank(toks(q['question']))]; b=list(np.argsort(-(E@v)))
        rk={}
        for l in (a,b):
            for n,i in enumerate(l[:300]): rk[i]=rk.get(i,0)+1/(30+n)
        c=sorted(rk,key=lambda i:-rk[i])
        for name,l in (('words',a),('meaning',b),('both',c)): R[name].append(min([l.index(i)+1 for i in g[0] if i in l] or [9999]))
print('seconds',round(time.time()-t))
for k,v in R.items(): print(f'{k:8} n {len(v)} '+'  '.join(f'top {n} {sum(x<=n for x in v)/len(v):.3f}' for n in (1,3,5,10,20,40,60,100)))
