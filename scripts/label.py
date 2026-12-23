"""Gives each cut picture the character that the publisher prints at the same place.  label.py -> data/labelled.pkl
One entry per picture: (article, font, code, codes of the font on the page, times, picture, Counter of publisher characters)"""
import sys,re,pickle,collections,unicodedata,numpy as np
from pathlib import Path
from multiprocessing import Pool
sys.path.insert(0,'/home/user/htpd/tests/bench'); import articles as ar
S=Path('/tmp/htpd-work/data'); K=8
SAME=str.maketrans({'∆':'Δ','∑':'Σ','∏':'Π','⋅':'·','∙':'·','º':'°','˚':'°','∘':'°','◦':'°','⩽':'≤','⩾':'≥','✕':'×','−':'-','–':'-','—':'-','‐':'-','‑':'-','‒':'-','’':"'",'‘':"'",'“':'"','”':'"'})
def parts(c):   # comparable characters of one character
    return [x for x in unicodedata.normalize('NFKC',chr(c) if isinstance(c,int) else c).translate(SAME) if not x.isspace() and unicodedata.category(x) not in ('Cf','Mn')]
def one(name):
    old=(S/'pmctrain'/name).is_dir(); folder=S/('pmctrain' if old else 'pmcmore'); shapes_in=S/('shapes' if old else 'shapes2')
    try: root=ar.ElementTree.fromstring((folder/name/'a.xml').read_bytes())
    except ar.ElementTree.ParseError: return None
    xml=ar.text_of(root,{'tex-math'})
    raw=[c for c in xml if not c.isspace() and unicodedata.category(c) not in ('Cf','Mn')]
    x='';back=[]
    for i,c in enumerate(raw):
        for p in parts(c): x+=p; back.append(i)
    at=collections.defaultdict(list)
    for i in range(K,len(x)): at[x[i-K:i]].append(i)
    shapes={}; votes=collections.defaultdict(collections.Counter); times=collections.Counter()
    for l in open(shapes_in/f'{name}.txt',encoding='utf-8',errors='replace'):
        f=l.split()
        if f[0]=='SHAPE':
            shapes[int(f[1])]=(f[2],int(f[3],16),int(f[4]),f[5]); continue
        t=''; who=[]   # who: number of the glyph, or None inside a ligature
        for w in f[1:]:
            c,s=w.split(':'); c=int(c,16); s=int(s)
            if s<0: continue
            times[s]+=1; ps=parts(c) if 32<=c<0xD800 or 0xF900<=c<0xFFF0 else ['\0']
            for p in ps: t+=p; who.append(s if len(ps)==1 else None)
        for i in range(K,len(t)-K):
            if who[i] is None: continue
            found={raw[back[j]] for j in at.get(t[i-K:i],()) if x[j+1:j+1+K]==t[i+1:i+1+K]}
            if len(found)==1: votes[who[i]][found.pop()]+=1
    return name,[(name,f,c,u,times[i],None if p in('none','empty') else np.frombuffer(bytes.fromhex(p),np.uint8),p if p in('none','empty') else '',dict(votes[i])) for i,(f,c,u,p) in shapes.items()],set(xml)
if __name__=='__main__':
    ids=(S/sys.argv[1]).read_text().split()
    with Pool(4) as p: R=[r for r in p.map(one,ids,chunksize=4) if r]
    pickle.dump(R,open(S/sys.argv[2],'wb')); n=sum(len(r[1]) for r in R); l=sum(bool(g[7]) for r in R for g in r[1]); print(len(R),'articles,',n,'pictures,',l,'with a publisher character')
