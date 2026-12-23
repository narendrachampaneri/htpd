"""word_faults.py FILE: words of the file that differ from the publisher's text only by a hyphen or a missing space (dev articles)."""
import sys,re,collections,unicodedata
sys.path.insert(0,'/home/user/htpd/tests/bench'); import run_bench as rb, articles as ar
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
D=Path('/home/user/htpd/build/articles/dev'); W=Path('/home/user/htpd/build/bench/work/articles')
WORD=re.compile(r"[^\W\d_]+(?:-[^\W\d_]+)*")
n=lambda s: unicodedata.normalize('NFKC',s).replace('\u2010','-').replace('\u2011','-').replace('\u00ad','')
def one(x):
    f=W/(x+'.htpd'); T=ar.truth((D/(x+'.xml')).read_bytes())
    root=ar.ElementTree.fromstring((D/(x+'.xml')).read_bytes()); full=n(' '.join(' '.join(e.itertext()) for e in root if ar.kind_of(e) in ('front','body','back')))
    low=full.lower(); vocab=set(WORD.findall(low)); pairs=set(zip(*(lambda w:(w,w[1:]))(re.findall(r"[^\W\d_]+",low))))
    h=rb.parse_htpd(f); c=collections.Counter(); ex=collections.defaultdict(list)
    for u,ls in h.units:
        if u!='p': continue
        for w in WORD.findall(n(' '.join(l for _,l in ls)).lower()):
            c['words']+=1
            if w in vocab: continue
            if '-' in w and w.replace('-','') in vocab: c['broken']+=1; ex['broken'].append(w); continue
            if '-' not in w and len(w)>3:
                k=next((i for i in range(1,len(w)) if (w[:i],w[i:]) in pairs),None)
                if k: c['joined']+=1; ex['joined'].append(w[:k]+'|'+w[k:]); continue
            c['other']+=1; ex['other'].append(w)
    return x,c,ex
if __name__=='__main__':
    with ProcessPoolExecutor(4) as e: R=list(e.map(one,[p.stem for p in sorted(D.glob('*.pdf'))]))
    t=collections.Counter()
    for _,c,_ in R: t.update(c)
    print(dict(t)); 
    for k in ('broken','joined'):
        d=sorted(((c[k],x,ex[k][:7]) for x,c,ex in R),reverse=True); print(k,'documents with any:',sum(a>0 for a,_,_ in d),'| more than 20:',sum(a>20 for a,_,_ in d)); [print('   ',a) for a in d[:6]]
