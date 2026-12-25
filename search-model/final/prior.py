import pickle,math
from collections import defaultdict
D=pickle.load(open('nbs_final.pkl','rb')); BUD=(300,500,700,1000,1500,2000,3000); SETS=('natural','held','tuning')
def grow(d,c,m,budget,head=9,per=0):
    size,path=d['size'],d['path']; order=sorted(c,key=lambda i:-m[i]); got=set(); n=0
    for i in order:
        j=(i-1 in got and path[i-1]==path[i])+(i+1 in got and i+1<len(path) and path[i+1]==path[i])
        cost=size[i]+(head if j==0 else 0 if j==1 else -head)+(d['head'][i] if not j else 0)
        if got and n+cost>budget: continue
        got.add(i); n+=cost
    return got
def run(label,f,read=80):
    hit=defaultdict(list)
    for d in D:
        for q in d['q']:
            if q['an'] is None: continue
            c,s=q['c'][:read],q['s'][:read]; m=f(d,c,s)
            for b in BUD:
                t=' '.join(d['n'][i] for i in sorted(grow(d,c,m,b))); hit[d['name'],b].append(all(x in t for x in q['an']))
    print(f'{label:28}',' | '.join(k+' '+' '.join(f"{sum(hit[k,b])/len(hit[k,b]):.3f}" for b in BUD) for k in SETS))
run('judge only',lambda d,c,s:dict(zip(c,s)))
for lam in (0.1,0.2,0.3,0.5): run(f'- {lam} log(3+place)',lambda d,c,s,lam=lam:{i:x-lam*math.log(3+r) for r,(i,x) in enumerate(zip(c,s))})
for lam in (0.1,0.2,0.4): run(f'- {lam} log(size)',lambda d,c,s,lam=lam:{i:x-lam*math.log(max(10,d['size'][i])) for i,x in zip(c,s)})
for lam in (0.1,0.2,0.4): run(f'+ {lam} log(size)',lambda d,c,s,lam=lam:{i:x+lam*math.log(max(10,d['size'][i])) for i,x in zip(c,s)})
