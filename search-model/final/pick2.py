"""What to read, what to hand out, when to be unsure - from the scores of nbs2.py (nbs_NAME.pkl). No network runs here."""
import sys,pickle
from collections import defaultdict
D=pickle.load(open(f'nbs_{sys.argv[1]}.pkl','rb')); BUD=(300,500,700,1000,1500,2000,3000); SETS=('natural','held','tuning')
def norm(t): return t
def smooth(d,c,s,a):
    m=dict(zip(c,s)); low=min(s) if s else 0; P=d['path']; out=[]
    for i in c:
        near=max([m.get(j,low) for j in (i-1,i+1) if 0<=j<len(P) and P[j]==P[i]] or [low]); out.append(m[i]+a*max(0,near-m[i]))
    return out
def grow(d,c,s,budget,gap=8,head=9):
    m=dict(zip(c,s)); order=sorted(c,key=lambda i:-m[i]); size,path=d['size'],d['path']; got=set(); n=0
    for k,i in enumerate(order):
        if k and m[i]<m[order[0]]-gap: break
        j=(i-1 in got and path[i-1]==path[i])+(i+1 in got and i+1<len(path) and path[i+1]==path[i])
        cost=size[i]+(head if j==0 else 0 if j==1 else -head)+(d['head'][i] if not j else 0)
        if got and n+cost>budget: continue
        got.add(i); n+=cost
    return got,n
def run(label,read,a=0,gap=8,budgets=BUD):
    hit=defaultdict(list); tok=defaultdict(list)
    for d in D:
        for q in d['q']:
            if q['an'] is None: continue
            c,s=q['c'][:read],q['s'][:read]
            if a: s=smooth(d,c,s,a)
            for b in budgets:
                got,n=grow(d,c,s,b,gap) if c else (set(),0)
                hit[d['name'],b].append(all(any(True for _ in [0]) and x in ' '.join(d['n'][i] for i in sorted(got)) for x in q['an'])); tok[d['name'],b].append(n)
    m=lambda x:sum(x)/max(1,len(x))
    print(f'{label:26}',' | '.join(k+' '+' '.join(f"{m(hit[k,b]):.3f}" for b in budgets) for k in SETS),'| tokens',' '.join(f"{m(tok['natural',b]):.0f}" for b in budgets),flush=True)
print('budgets',BUD)
for r in (60,80,100,120,160,200): run(f'read {r}',r)
for r in (80,120,200):
    for a in (0.3,0.5,0.7): run(f'read {r} smooth {a}',r,a)
for g in (2,3,4,5,6): run(f'read 120 gap {g}',120,0,g)
for r in (80,100,120,200):          # the ceiling: everything that was read
    h=defaultdict(list)
    for d in D:
        for q in d['q']:
            if q['an'] is not None: t=' '.join(d['n'][i] for i in sorted(q['c'][:r])); h[d['name']].append(all(x in t for x in q['an']))
    print('ceiling',r,{k:round(sum(v)/len(v),3) for k,v in h.items()})
best=defaultdict(list)              # the best score: with an answer, without one
for d in D:
    for q in d['q']: best[d['name'],q['an'] is not None].append(max(q['s'][:120]) if q['s'] else -99)
for t in (-5,-4,-3.5,-3,-2.5,-2,-1.5,-1,-0.5,0,0.5,1):
    print('unsure below',t,' '.join(f"{k} wrongly {sum(x<t for x in best[k,True])/max(1,len(best[k,True])):.3f} rightly {sum(x<t for x in best[k,False])/max(1,len(best[k,False])):.3f};" for k in SETS))
