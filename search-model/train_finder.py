"""Teaches the word-vector table: question and right passage shall point the same way. Fast: only sums of word vectors."""
import time,torch,torch.nn as nn,torch.nn.functional as F,argparse; from common import *; from static1_lib import st
a=argparse.ArgumentParser(); a.add_argument('--out',default='finder.npy'); a.add_argument('--dim',type=int,default=128); a.add_argument('--epochs',type=int,default=8); a.add_argument('--lr',type=float,default=2e-3); a.add_argument('--keep',type=float,default=1.0); a.add_argument('--threads',type=int,default=2); a.add_argument('--batch',type=int,default=128); a.add_argument('--hold',type=int,default=1); A=a.parse_args()
torch.set_num_threads(A.threads); torch.manual_seed(1); rnd=random.Random(1); W0=torch.tensor(st('m/potion8/model.safetensors')['embeddings'].astype(np.float32).copy()); ex=[json.loads(l) for f in sorted(glob.glob('lab/*.jsonl')) for l in open(f)]; docs={}; HOLD=set(open('hold.txt').read().strip().split(',')) if A.hold else set()
P0=torch.tensor(np.linalg.svd(W0.numpy(),full_matrices=False)[2][:A.dim].T.copy())
class Finder(nn.Module):
    def __init__(s): super().__init__(); s.d=nn.Embedding(len(W0),W0.shape[1]); nn.init.zeros_(s.d.weight); s.w=nn.Parameter(torch.zeros(len(W0))); s.P=nn.Parameter(P0.clone()); s.t=nn.Parameter(torch.tensor(3.0))
    def table(s): return ((W0+s.d.weight)*torch.exp(s.w)[:,None])@s.P
    def enc(s,ids):
        L=[len(x) for x in ids]; f=torch.tensor([t for x in ids for t in x],dtype=torch.long); o=torch.tensor(np.cumsum([0]+L[:-1])); v=(W0[f]+s.d(f))*torch.exp(s.w[f])[:,None]; r=torch.repeat_interleave(torch.arange(len(ids)),torch.tensor(L)); out=torch.zeros(len(ids),W0.shape[1]).index_add(0,r,v); return F.normalize(out@s.P,dim=1)
M=Finder(); opt=torch.optim.Adam([dict(params=[M.w,M.P,M.t],lr=A.lr),dict(params=M.d.parameters(),lr=A.lr)]); data=[]
for e in ex:
    if not e['ok'] or e['doc'] in HOLD: continue
    d=(e['doc'],e.get('m',0))
    if d not in docs: docs[d]=pickle.load(open(N+('cache_m/' if d[1] else 'cache/')+e['doc']+'.htpd.pkl','rb'))['f']
    f=docs[d]; q=FT.ids(e['q']); pos=[i for j,i in enumerate(e['c']) if j<e['g'] or e['s'][j]>1.0]; neg=[i for j,i in enumerate(e['c']) if j>=e['g'] and e['s'][j]<-1.0]
    if q and pos and neg: data.append((q,[f[i] for i in pos if f[i]],[f[i] for i in neg if f[i]]))
print('questions',len(data)); t0=time.time(); steps=len(data)*A.epochs//A.batch; s=0
for ep in range(A.epochs):
    rnd.shuffle(data); run=0; k=0
    for i in range(0,len(data)-A.batch+1,A.batch):
        b=data[i:i+A.batch]; Q=M.enc([x[0] for x in b]); P=M.enc([rnd.choice(x[1]) for x in b]); H=M.enc([y for x in b for y in rnd.choices(x[2],k=6)]).view(len(b),6,-1); z=torch.exp(M.t); y=torch.cat([Q@P.T,(Q[:,None]*H).sum(2)],1)*z; loss=F.cross_entropy(y,torch.arange(len(b)))+A.keep*(M.d.weight[[t for x in b for t in x[0]]]**2).sum(1).mean()+0.02*(M.w[[t for x in b for t in x[0]]]**2).mean()
        loss.backward(); opt.step(); opt.zero_grad(); s+=1; run+=loss.item(); k+=1
        for g in opt.param_groups: g['lr']=A.lr*max(0.05,1-s/max(1,steps))
    print('epoch',ep+1,'loss',round(run/max(1,k),3),'minutes',round((time.time()-t0)/60,1),flush=True)
with torch.no_grad(): np.save(A.out,M.table().numpy())
