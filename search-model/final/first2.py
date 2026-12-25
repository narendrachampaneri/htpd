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
        st=stems(q); qv=finder.meaning([finder.pieces.cut(q)])[0]
        L=dict(words=s.words.rank(st)[:300],mean=[int(i) for i in np.argsort(-(s.meaning@qv))[:300]],
               words_path=s.words_path.rank(st)[:300],mean_path=[int(i) for i in np.argsort(-(s.meaning_path@qv))[:300]],
               win=s.words_win.rank(st)[:300])
        L['secrank']=s.words_sec.rank(st)
        sec=[]
        for g in s.words_sec.rank(st)[:60]: sec+=s.secs[g][:40]
        L['sec']=sec[:300]
        # window of the finder: mean of neighbours
        near=s.meaning@qv; w=near.copy()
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
V={'now':lambda d,L:fuse([L['words'],L['mean']]),'+sec':lambda d,L:fuse([L['words'],L['mean'],L['sec']])}
for w in (.25,.5,1):
    for ks in (10,30):
        V[f'bonus w {w} ks {ks}']=lambda d,L,w=w,ks=ks:bysec(d,L,w,30,ks)
        V[f'only w {w} ks {ks}']=lambda d,L,w=w,ks=ks:only(d,L,w,30,ks)
V['bonus .5/30 path mean']=lambda d,L:bysec(d,L,.5,30,30,lists=('words','mean_path'))
V['bonus .5/30 +win']=lambda d,L:bysec(d,L,.5,30,30,lists=('words','mean','win'))
V['bonus .5/30 +win+mw']=lambda d,L:bysec(d,L,.5,30,30,lists=('words','mean','win','mean_win'))
hit={v:{s:defaultdict(list) for s in sets} for v in V}
import pickle
docs={}
for s,(qs,folder) in sets.items():
    by=defaultdict(list)
    for q in qs:
        if q['answerable']: by[q['doc']].append(q)
    for name,asked in by.items():
        d=docs[s,name]=Doc(folder/f'{name}.htpd')
        for q in asked:
            an=[norm(q[a]) for a in ('a','a2') if q.get(a)]; L=d.lists(q['q'])
            for v,f in V.items():
                o=f(d,L)
                for r in READ:
                    t=' '.join(d.n[i] for i in sorted(o[:r])); hit[v][s][r].append(all(x in t for x in an))
print(f'{"":24}'+' | '.join(f'{s} '+' '.join(f'{r:5}' for r in READ) for s in sets))
for v in V: print(f'{v:24}'+' | '.join(f'{s} '+' '.join(f'{sum(hit[v][s][r])/len(hit[v][s][r]):.3f}' for r in READ) for s in sets))
