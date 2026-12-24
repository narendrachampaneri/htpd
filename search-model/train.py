"""Teaches a small network with the scores of the teacher and the passages that the question was written for."""
import time,torch,torch.nn.functional as F,argparse; from common import *; import bert
a=argparse.ArgumentParser(); a.add_argument('--start'); a.add_argument('--out'); a.add_argument('--lr',type=float,default=1e-4); a.add_argument('--epochs',type=float,default=4); a.add_argument('--groups',type=int,default=8); a.add_argument('--size',type=int,default=12); a.add_argument('--threads',type=int,default=3); a.add_argument('--gold',type=float,default=0.5); a.add_argument('--point',type=float,default=0.3); a.add_argument('--drop',type=float,default=0.1); a.add_argument('--hold',default=''); a.add_argument('--minutes',type=float,default=1e9); A=a.parse_args()
torch.set_num_threads(A.threads); torch.manual_seed(1); rnd=random.Random(1); hold=set(A.hold.split(',')) if A.hold else set()
ex=[json.loads(l) for f in sorted(glob.glob('lab/*.jsonl')) for l in open(f)]; ex=[e for e in ex if e['doc'] not in hold and len(e['c'])>=6]; T=bert.tok('m/ce-l2h128'); M=bert.load(A.start); docs={}; ids={}
for e in ex:
    e['doc']=(e['doc'],e.get('m',0))
    if e['doc'] not in docs: docs[e['doc']]=pickle.load(open(N+('cache_m/' if e['doc'][1] else 'cache/')+e['doc'][0]+'.htpd.pkl','rb'))['t']
    e['qi']=T.ids(e['q'])[:40]; e['pi']=[ids.setdefault((e['doc'],i),None) or ids.__setitem__((e['doc'],i),T.ids(docs[e['doc']][i])[:150]) or ids[(e['doc'],i)] for i in e['c']]
print('questions',len(ex),'passages',len(ids),flush=True)
def coll(b):
    seqs=[]; ts=[]; gs=[]; shape=[]
    for e in b:
        n=len(e['c']); keep=list(range(e['g']))+rnd.sample(range(e['g'],n),min(A.size-e['g'],n-e['g'])); seqs+=[([101]+e['qi']+[102],e['pi'][i][:157-len(e['qi'])]+[102]) for i in keep]; ts.append([e['s'][i] for i in keep]); gs.append(e['g'] if e['ok'] else 0); shape.append(len(keep))
    L=max(len(x)+len(y) for x,y in seqs); I=torch.zeros(len(seqs),L,dtype=torch.long); Y=torch.zeros_like(I); K=torch.zeros_like(I)
    for j,(x,y) in enumerate(seqs): I[j,:len(x)+len(y)]=torch.tensor(x+y); Y[j,len(x):len(x)+len(y)]=1; K[j,:len(x)+len(y)]=1
    return I,Y,K,ts,gs,shape
dec=[p for n,p in M.named_parameters() if p.ndim>1]; nod=[p for n,p in M.named_parameters() if p.ndim<=1]; opt=torch.optim.AdamW([dict(params=dec,weight_decay=.01),dict(params=nod,weight_decay=0)],lr=A.lr); steps=int(len(ex)*A.epochs/A.groups); sch=torch.optim.lr_scheduler.LambdaLR(opt,lambda s:min(1,(s+1)/(0.06*steps+1))*max(0.02,1-s/steps)); M.train(); M.p=A.drop; t0=time.time(); run=0; order=[]
for step in range(steps):
    if len(order)<A.groups: order=ex[:]; rnd.shuffle(order)
    b=[order.pop() for _ in range(A.groups)]; I,Y,K,ts,gs,shape=coll(b)
    with torch.autocast('cpu',torch.bfloat16): y=M(I,Y,K)
    y=y.float()[:,0]; loss=0; at=0
    for t,g,n in zip(ts,gs,shape):
        s=y[at:at+n]; at+=n; t=torch.tensor(t); q=F.softmax(t/1.5,0)
        if g: h=torch.zeros(n); h[:g]=1/g; q=(1-A.gold)*q+A.gold*h
        loss=loss-(q*F.log_softmax(s,0)).sum()/len(ts)+A.point*F.binary_cross_entropy_with_logits(s,torch.sigmoid(t))/len(ts)
    loss.backward(); torch.nn.utils.clip_grad_norm_(M.parameters(),1.0); opt.step(); opt.zero_grad(); sch.step(); run+=loss.item()
    if (step+1)%200==0 or step+1==steps: print('step',step+1,'of',steps,'loss',round(run/200,4),'minutes',round((time.time()-t0)/60,1),flush=True); run=0
    if time.time()-t0>A.minutes*60: print('time is up'); break
M.eval(); torch.save(dict(cfg=M.cfg,state=M.state_dict()),A.out); print('saved',A.out)
