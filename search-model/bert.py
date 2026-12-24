"""A small BERT in plain PyTorch: the same sums that the C++ program will do."""
import json, math, torch, torch.nn as nn, torch.nn.functional as F
class Layer(nn.Module):
    def __init__(s, h, a, f):
        super().__init__(); s.a=a; s.q=nn.Linear(h,h); s.k=nn.Linear(h,h); s.v=nn.Linear(h,h); s.o=nn.Linear(h,h); s.n1=nn.LayerNorm(h,eps=1e-12); s.f1=nn.Linear(h,f); s.f2=nn.Linear(f,h); s.n2=nn.LayerNorm(h,eps=1e-12)
    def forward(s, x, m, p=0.0):
        B,T,H=x.shape; sp=lambda y: y.view(B,T,s.a,H//s.a).transpose(1,2)
        y=F.scaled_dot_product_attention(sp(s.q(x)),sp(s.k(x)),sp(s.v(x)),attn_mask=m,dropout_p=p if s.training else 0.0).transpose(1,2).reshape(B,T,H)
        x=s.n1(x+F.dropout(s.o(y),p,s.training)); return s.n2(x+F.dropout(s.f2(F.gelu(s.f1(x))),p,s.training))
class Bert(nn.Module):
    def __init__(s, h, layers, a, f, vocab=30522, pos=512, out=1):
        super().__init__(); s.cfg=dict(h=h,layers=layers,a=a,f=f,vocab=vocab,pos=pos,out=out)
        s.we=nn.Embedding(vocab,h); s.pe=nn.Embedding(pos,h); s.te=nn.Embedding(2,h); s.n=nn.LayerNorm(h,eps=1e-12); s.l=nn.ModuleList(Layer(h,a,f) for _ in range(layers)); s.pool=nn.Linear(h,h); s.c=nn.Linear(h,out); s.p=0.0
    def forward(s, ids, types, mask):
        x=s.n(s.we(ids)+s.pe(torch.arange(ids.shape[1],device=ids.device))[None]+s.te(types)); x=F.dropout(x,s.p,s.training); m=mask[:,None,None,:].bool()
        for l in s.l: x=l(x,m,s.p)
        return s.c(F.dropout(torch.tanh(s.pool(x[:,0])),s.p,s.training))
def load(folder, out=None):
    c=json.load(open(folder+'/config.json')); d=torch.load(folder+'/pytorch_model.bin',map_location='cpu',weights_only=True)
    d={k.replace('gamma','weight').replace('beta','bias'):v for k,v in d.items()}
    n=out or (d['classifier.weight'].shape[0] if 'classifier.weight' in d else 1)
    m=Bert(c['hidden_size'],c['num_hidden_layers'],c['num_attention_heads'],c['intermediate_size'],c['vocab_size'],c['max_position_embeddings'],n); g=lambda k:d['bert.'+k] if 'bert.'+k in d else d[k]
    s={'we.weight':g('embeddings.word_embeddings.weight'),'pe.weight':g('embeddings.position_embeddings.weight'),'te.weight':g('embeddings.token_type_embeddings.weight'),'n.weight':g('embeddings.LayerNorm.weight'),'n.bias':g('embeddings.LayerNorm.bias')}
    for i in range(c['num_hidden_layers']):
        for a,b in (('q','attention.self.query'),('k','attention.self.key'),('v','attention.self.value'),('o','attention.output.dense'),('n1','attention.output.LayerNorm'),('f1','intermediate.dense'),('f2','output.dense'),('n2','output.LayerNorm')):
            for w in ('weight','bias'): s[f'l.{i}.{a}.{w}']=g(f'encoder.layer.{i}.{b}.{w}')
    for w in ('weight','bias'): s['pool.'+w]=g('pooler.dense.'+w)
    if 'classifier.weight' in d and d['classifier.weight'].shape[0]==n: s['c.weight'],s['c.bias']=d['classifier.weight'],d['classifier.bias']
    r=m.load_state_dict(s,strict=False); print(folder,c['hidden_size'],c['num_hidden_layers'],'missing',r.missing_keys,'params',sum(p.numel() for p in m.parameters())//1000,'k'); return m.eval()
from wp import Tok
def tok(folder): return Tok(folder)
def batch(T, pairs, q_max=40, n_max=160):
    enc=[]
    for q,p in pairs:
        a=T.ids(q)[:q_max]; b=T.ids(p)[:n_max-3-len(a)]; enc.append((a,b))
    L=max(len(a)+len(b)+3 for a,b in enc); ids=torch.zeros(len(enc),L,dtype=torch.long); ty=torch.zeros_like(ids); mk=torch.zeros_like(ids)
    for i,(a,b) in enumerate(enc):
        s=[101]+a+[102]+b+[102]; ids[i,:len(s)]=torch.tensor(s); ty[i,len(a)+2:len(s)]=1; mk[i,:len(s)]=1
    return ids,ty,mk
@torch.no_grad()
def score(m, T, pairs, bs=64, **kw):
    order=sorted(range(len(pairs)),key=lambda i:len(pairs[i][1])); out=[0.0]*len(pairs)
    for i in range(0,len(order),bs):
        o=order[i:i+bs]; 
        with torch.autocast('cpu',torch.bfloat16,enabled=m.cfg['h']>200): y=m(*batch(T,[pairs[j] for j in o],**kw)).float()
        y=(y[:,1]-y[:,0]) if y.shape[1]==2 else y[:,0]
        for j,v in zip(o,y.tolist()): out[j]=v
    return out
