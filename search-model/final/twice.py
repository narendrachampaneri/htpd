import pickle
from collections import defaultdict
D=pickle.load(open('nbs_final.pkl','rb'))
def grow(d,c,m,budget,once,head=9):
    size,path=d['size'],d['path']; order=sorted(c,key=lambda i:-m[i]); got=set(); n=0; seen=set(); skipped=0
    for i in order:
        if once and d['n'][i] in seen: skipped+=1; continue
        j=(i-1 in got and path[i-1]==path[i])+(i+1 in got and i+1<len(path) and path[i+1]==path[i])
        cost=size[i]+(head if j==0 else 0 if j==1 else -head)+(d['head'][i] if not j else 0)
        if got and n+cost>budget: continue
        got.add(i); n+=cost; seen.add(d['n'][i])
    return got,skipped
for once in (False,True):
    H=defaultdict(list); T=defaultdict(int); S=0; Q=0; aff=0
    for d in D:
        for q in d['q']:
            if q['an'] is None: continue
            c,s=q['c'][:100],q['s'][:100]; m=dict(zip(c,s))
            for b in (700,1500,3000):
                g,sk=grow(d,c,m,b,once); t=' '.join(d['n'][i] for i in sorted(g)); H[d['name'],b].append(all(x in t for x in q['an']))
                if b==1500:
                    tx=[d['n'][i] for i in g]; dup=len(tx)-len(set(tx)); S+=dup; Q+=len(tx); aff+=dup>0; T[d['doc']]+=dup
    print('once' if once else 'as is',{k:round(sum(v)/len(v),3) for k,v in H.items()},'duplicate passages in 1500-token answers',S,'of',Q,'questions touched',aff, dict(sorted(T.items(),key=lambda x:-x[1])[:5]))
