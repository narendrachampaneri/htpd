"""How often does the passage with the answer reach the judge? Variants of the first step. Development questions only."""
import sys,json,math
from collections import defaultdict
from pathlib import Path
import numpy as np
from eval.questions import norm
from model.search.candidates import Document,Finder,FUSE
from model.search.evaluate import read
from model.search.get_models import FINDER,finder_table
from model.search.word_search import WordSearch,stems
N=Path('../nn'); finder=Finder(FINDER,finder_table())
sets={'natural':(read([N/'nat374.jsonl']),N/'ndocs_new'),'held':(read([N/'nat12.jsonl']),Path('../qa/docs_new'))}
READ=(60,80,100,120,160,200)
class Doc(Document):
    def __init__(s,f):
        super().__init__(f,finder)
        s.n=[norm(p.text) for p in s.passages]
        P=s.passages
        s.path=[p.title for p in P]
        s.words_path=WordSearch([stems(p.text)+stems(p.head)+stems(p.title.replace(' > ',' ')) for p in P])
        s.meaning_path=finder.meaning([finder.pieces.cut(p.title.replace(' > ','. ')+'. '+t) for p,t in zip(P,s.texts)])
        # sections as a whole
        by=defaultdict(list)
        for i,p in enumerate(P): by[p.section].append(i)
        s.secs=list(by.values())
        s.words_sec=WordSearch([sum((stems(P[i].text) for i in g),[])+stems(P[g[0]].title.replace(' > ',' ')) for g in s.secs])
        # windows of three passages
        s.words_win=WordSearch([sum((stems(P[j].text) for j in range(max(0,i-1),min(len(P),i+2)) if P[j].section==P[i].section),[])+stems(P[i].title.split(' > ')[-1]) for i in range(len(P))])
        s.sec_of=[p.section for p in P]
    def lists(s,q):
        st=stems(q); near=None; qv=finder.meaning([finder.pieces.cut(q)])[0]
        L=dict(words=s.words.rank(st)[:300],mean=[int(i) for i in np.argsort(-(s.meaning@qv))[:300]],
               words_path=s.words_path.rank(st)[:300],mean_path=[int(i) for i in np.argsort(-(s.meaning_path@qv))[:300]],
               win=s.words_win.rank(st)[:300])
        near=s.meaning@qv
        import collections
        ws=s.words; sco=collections.defaultdict(float)
        for word in dict.fromkeys(st):
            for i,n in ws.places.get(word,()): sco[i]+=ws.weight[word]*n*2.2/(n+1.2*(1-.6+.6*ws.length[i]/ws.usual))
        for a in (0.3,0.5,0.7,1.0):
            sm={}
            for i in {j for x in sco for j in (x-1,x,x+1) if 0<=j<len(s.sec_of) and s.sec_of[j]==s.sec_of[x]}:
                nb=max([sco.get(j,0.0) for j in (i-1,i+1) if 0<=j<len(s.sec_of) and s.sec_of[j]==s.sec_of[i]] or [0.0]); sm[i]=sco.get(i,0.0)+a*max(0,nb-sco.get(i,0.0))
            L['wsm',a]=sorted(sm,key=lambda i:-sm[i])[:300]
            su={i:sco.get(i,0.0)+a*sum(sco.get(j,0.0) for j in (i-1,i+1) if 0<=j<len(s.sec_of) and s.sec_of[j]==s.sec_of[i]) for i in sm}
            L['wsu',a]=sorted(su,key=lambda i:-su[i])[:300]
            w=near.copy()
            for i in range(len(near)):
                for j in (i-1,i+1):
                    if 0<=j<len(near) and s.sec_of[j]==s.sec_of[i]: w[i]=max(w[i],near[i]+a*max(0,near[j]-near[i]))
            L['msm',a]=[int(i) for i in np.argsort(-w)[:300]]
        L['secrank']=s.words_sec.rank(st)
        sec=[]
        for g in s.words_sec.rank(st)[:60]: sec+=s.secs[g][:40]
        L['sec']=sec[:300]
        # window of the finder: mean of neighbours
        w=near.copy()
        for i in range(len(near)):
            for j in (i-1,i+1):
                if 0<=j<len(near) and s.sec_of[j]==s.sec_of[i]: w[i]+=0.5*max(0,near[j]-near[i])
        L['mean_win']=[int(i) for i in np.argsort(-w)[:300]]
        return L
def fuse(lists,k=FUSE,n=100,w=None):
    sc={}
    for a,l in enumerate(lists):
        for r,i in enumerate(l[:n]): sc[i]=sc.get(i,0)+(w[a] if w else 1)/(k+r)
    return sorted(sc,key=lambda i:-sc[i])
def beside(order,sec_of,top):
    out=[]; seen=set()
    for r,i in enumerate(order):
        for j in ([i,i+1,i-1] if r<top else [i]):
            if 0<=j<len(sec_of) and sec_of[j]==sec_of[i] and j not in seen: seen.add(j); out.append(j)
    return out
def bysec(d,L,w=1.0,k=30,ks=10,n=100,ns=60,lists=('words','mean')):
    sc={}
    for l in lists:
        for r,i in enumerate(L[l][:n]): sc[i]=sc.get(i,0)+1/(k+r)
    for r,g in enumerate(L['secrank'][:ns]):
        for i in d.secs[g]: sc[i]=sc.get(i,0)+w/(ks+r)
    return sorted(sc,key=lambda i:-sc[i])
def only(d,L,w=1.0,k=30,ks=10,n=300,lists=('words','mean')):   # the section only lifts passages that a list names
    sc={}
    for l in lists:
        for r,i in enumerate(L[l][:n]): sc[i]=sc.get(i,0)+1/(k+r)
    rank={i:r for r,g in enumerate(L['secrank']) for i in d.secs[g]}
    for i in sc:
        if i in rank: sc[i]+=w/(ks+rank[i])
    return sorted(sc,key=lambda i:-sc[i])
def lift(d,L,a,n=100,k=30,add=False,only=False):
    f={}
    for l in ('words','mean'):
        for r,i in enumerate(L[l][:n]): f[i]=f.get(i,0)+1/(k+r)
    out={}
    for i in {j for x in f for j in ((x,) if only else (x-1,x,x+1)) if 0<=j<len(d.sec_of) and d.sec_of[j]==d.sec_of[x]}:
        nb=[f.get(j,0) for j in (i-1,i+1) if 0<=j<len(d.sec_of) and d.sec_of[j]==d.sec_of[i]] or [0]; own=f.get(i,0)
        out[i]=own+a*(sum(nb) if add else max(0,max(nb)-own))
    return sorted(out,key=lambda i:(-out[i],i))
V={'now':lambda d,L:fuse([L['words'],L['mean']]),'max 0.7':lambda d,L:fuse([L['words'],L['mean'],L['wsm',.7],L['msm',.7]])}
for a in (0.3,0.5,0.7): V[f'lift {a}']=lambda d,L,a=a:lift(d,L,a)
for a in (0.3,0.5): V[f'lift {a} k10']=lambda d,L,a=a:lift(d,L,a,k=10)
for a in (0.2,0.3,0.5): V[f'add {a}']=lambda d,L,a=a:lift(d,L,a,add=True)
V['lift .5 n 200']=lambda d,L:lift(d,L,.5,n=200)
V['add .3 n 200']=lambda d,L:lift(d,L,.3,n=200,add=True)
V['lift .5 only']=lambda d,L:lift(d,L,.5,only=True)
import pickle,torch,time
from htpd_reader.tokens import count_tokens
from model.search.network import Judge,scores
from model.search.word_pieces import WordPieces
from model.search.get_models import JUDGE
sys.path.insert(0,'../nn')
torch.set_num_threads(4)
known={}
for d in pickle.load(open('../nn/nbs_final.pkl','rb')):
    for q in d['q']: known[d['name'],d['doc'],q['q']]=dict(zip(q['c'],q['s']))
judge=Judge.open(Path('../nn/judge1.pt')); pieces=WordPieces.of_judge(JUDGE)
def grow(d,c,m,budget,head=9):
    order=sorted(c,key=lambda i:-m[i]); got=set(); n=0
    for i in order:
        j=(i-1 in got and d.sec_of[i-1]==d.sec_of[i])+(i+1 in got and i+1<len(d.sec_of) and d.sec_of[i+1]==d.sec_of[i])
        cost=d.size[i]+(head if j==0 else 0 if j==1 else -head)+(d.head[i] if not j else 0)
        if got and n+cost>budget: continue
        got.add(i); n+=cost
    return got
BUD=(300,500,700,1000,1500,2000,3000); H=defaultdict(list); new=0; t0=time.time(); keep=[]
for s,(qs,folder) in sets.items():
    by=defaultdict(list)
    for q in qs:
        if q['answerable']: by[q['doc']].append(q)
    for name,asked in by.items():
        d=Doc(folder/f'{name}.htpd'); d.size=[count_tokens(p.text) for p in d.passages]; d.head=[count_tokens(p.head) for p in d.passages]
        for q in asked:
            an=[norm(q[a]) for a in ('a','a2') if q.get(a)]; L=d.lists(q['q']); m=known[s,name,q['q']]
            orders={v:f(d,L)[:120] for v,f in V.items()}
            miss=sorted({i for o in orders.values() for i in o}-set(m)); new+=len(miss)
            if miss and known.setdefault('x',0) is not None: m.update(zip(miss,(float(x) for x in scores(judge,pieces,q['q'],[d.texts[i] for i in miss]))))
            for v,o in orders.items():
                for r in (80,100):
                    for b in BUD:
                        t=' '.join(d.n[i] for i in sorted(grow(d,o[:r],m,b))); H[v,r,s,b].append(all(x in t for x in an))
        print(s,name,new,round(time.time()-t0),file=sys.stderr,flush=True)
pickle.dump(dict(H),open('../nn/first5.pkl','wb'))
for v in V:
    for r in (80,100): print(f'{v:22}{r:4} '+' | '.join(f'{s} '+' '.join(f"{sum(H[v,r,s,b])/len(H[v,r,s,b]):.3f}" for b in BUD) for s in sets))
