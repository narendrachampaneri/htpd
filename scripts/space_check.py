"""For every space that came back: does the publisher's text have it? (compares the texts letter by letter)"""
import sys,re,collections,unicodedata,subprocess
sys.path.insert(0,'/home/user/htpd/tests/bench'); import run_bench as rb, articles as ar
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
ROOT=Path('/home/user/htpd'); T=Path('/tmp/htpd-work/work-now')
n=lambda s: unicodedata.normalize('NFKC',s)
def texts(f):
    h=rb.parse_htpd(f); return [' '.join(l for _,l in ls) for u,ls in h.units]
def one(a):
    part,x,old,new=a; pdf=ROOT/f'build/articles/{part}/{x}.pdf'; out=[]
    fs=[]
    for k,b in (('o',old),('n',new)):
        f=T/f'{x}.{k}.htpd'; subprocess.run([b,'convert',str(pdf),'--single','-o',str(f),'--force','-q','--figures','off','--ocr','off'],check=True); fs.append('\n'.join(texts(f))); f.unlink()
    root=ar.ElementTree.fromstring(pdf.with_suffix('.xml').read_bytes()); truth=re.sub(r'\s+',' ',n(' '.join(root.itertext())))
    def marks(t):   # letters without spaces, and the positions that have a space behind them
        s=[];g=set()
        for c in t:
            if c.isspace(): g.add(len(s))
            else: s.append(c)
        return ''.join(s),g
    vocab={re.sub(r'^\W+|\W+$','',w) for w in truth.lower().split()}
    (so,go),(sn,gn)=marks(fs[0]),marks(fs[1])
    if so!=sn: return x,part,None,[]
    low=truth.lower()
    for g in sorted(gn^go):
        a,b=n(sn[max(0,g-6):g]).lower(),n(sn[g:g+6]).lower()
        joined,spaced=(a+b) in re.sub(r'\s','',low),False
        # the same letters in the truth: with or without a space at this place
        pat=r'\s*'.join(map(re.escape,a))+r'(\s*)'+r'\s*'.join(map(re.escape,b)); m=[bool(k) for k in re.findall(pat,low)]
        kind='unknown' if not m else 'space' if all(m) else 'none' if not any(m) else 'both'
        if not m:   # the place is not in the publisher's text: do the words on both sides stand there?
            i=g
            while i>0 and i not in gn and g-i<30 or i==g: i-=1
            j=g+1
            while j<len(sn) and j not in gn and j-g<30: j+=1
            st=lambda w: re.sub(r'^\W+|\W+$','',n(w).lower())
            l,r=st(sn[i:g]),st(sn[g:j]); V=vocab; J=st(sn[i:j])
            kind='unknown: words say space' if l in V and r in V and J not in V else 'unknown: words say none' if J in V and not (l in V and r in V) else 'unknown: open'
        out.append((kind,'back' if g in gn else 'gone',sn[max(0,g-14):g]+'_'+sn[g:g+14]))
    return x,part,True,out
if __name__=='__main__':
    old,new=sys.argv[1:3]; jobs=[(p,f.stem,old,new) for p in ('dev','test') for f in sorted((ROOT/f'build/articles/{p}').glob('*.pdf'))]
    with ProcessPoolExecutor(4) as e: R=list(e.map(one,jobs))
    for part in ('dev','test'):
        c=collections.Counter((k,d) for x,p,ok,o in R if p==part for k,d,_ in o); print(part,dict(c),'letters differ in',[x for x,p,ok,o in R if p==part and ok is None])
    bad=[(x,t) for x,p,ok,o in R if p=='dev' for k,d,t in o if k=='none']; by=collections.Counter(x for x,_ in bad); print('the publisher has no space here:',by.most_common(12))
    for K in ('none','unknown: words say space','unknown: words say none','unknown: open','both'):
        L=[(x,d,t) for x,p,ok,o in R if p=='dev' for k,d,t in o if k==K]; print('==',K,len(L),'in the learning part')
        for x,d,t in L[:int(sys.argv[3])]: print('   ',x,d,t)
