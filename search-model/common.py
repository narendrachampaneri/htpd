import sys,json,glob,os,pickle,collections,random,numpy as np
import os as _os
if _os.environ.get('PM'): from passages_m import *
else: from passages import *
from bm import *; from wp import Tok
S='/tmp/claude-0/s/757132536798/scratchpad/'; QA=S+'qa/'; N=S+'nn/'
class FTok(Tok):
    def __init__(s,f): s.v=json.load(open(f+'/tokenizer.json'))['model']['vocab']; s.c={}
    def piece(s,w): r=Tok.piece(s,w); return [] if r==[100] or 1 in r[:1] and w!='[UNK]' else r
FT=FTok(N+'m/potion8'); UNK=FT.v.get('[UNK]'); FW=np.load(N+'potion8_128.npy')
def ptext(p): return p['path'].split(' > ')[-1]+'. '+(p['head']+' ' if p['head'] else '')+p['text']
def vec(W,ids): v=np.stack([W[x].sum(0) if len(x) else np.zeros(W.shape[1],np.float32) for x in ids]); return v/(np.linalg.norm(v,axis=1,keepdims=True)+1e-9)
class Doc:
    def __init__(s,path):
        c=N+('cache_m/' if os.environ.get('PM') else 'cache/')+os.path.basename(path)+'.pkl'
        if os.path.exists(c): s.__dict__.update(pickle.load(open(c,'rb')))
        else:
            s.ps=passages(open_bundle(path)); s.t=[ptext(p) for p in s.ps]; s.n=[norm((p['head']+'\n' if p['head'] else '')+p['text']) for p in s.ps]; s.w=[toks(p['text'])+toks(p['head'])+toks(p['path'].split(' > ')[-1]) for p in s.ps]; s.f=[FT.ids(t) for t in s.t]
            os.makedirs(os.path.dirname(c),exist_ok=True); pickle.dump(s.__dict__,open(c+f'.{os.getpid()}','wb')); os.replace(c+f'.{os.getpid()}',c)
        s.bm=BM(s.w); s.V=vec(FW,s.f)
    def cand(s,q,k=100,W=None):
        a=[i for i,_ in s.bm.rank(toks(q))[:k]]; v=vec(FW if W is None else W,[FT.ids(q)])[0]; V=s.V if W is None else vec(W,s.f); b=[int(i) for i in np.argsort(-(V@v))[:k]]; r={}
        for l in (a,b):
            for n,i in enumerate(l): r[i]=r.get(i,0)+1/(30+n)
        return sorted(r,key=lambda i:-r[i])
