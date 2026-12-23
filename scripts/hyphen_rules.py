"""How safely can a word broken at the end of a line be put together? Only line ends count (from pdftotext of the same page)."""
import sys,re,collections,unicodedata,subprocess
sys.path.insert(0,'/home/user/htpd/tests/bench'); import run_bench as rb, articles as ar
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
D=Path('/home/user/htpd/build/articles/dev'); W=Path('/home/user/htpd/build/bench/work/articles')
WORD=re.compile(r"[^\W\d_]+(?:-[^\W\d_]+)*")
n=lambda s: unicodedata.normalize('NFKC',s).replace('\u2010','-').replace('\u2011','-').replace('\u00ad','')
def one(x):
    raw=(D/(x+'.xml')).read_bytes(); root=ar.ElementTree.fromstring(raw)
    truth=collections.Counter(WORD.findall(n(' '.join(' '.join(e.itertext()) for e in root)).lower()))
    h=rb.parse_htpd(W/(x+'.htpd')); text=[n(' '.join(l for _,l in ls)) for u,ls in h.units if u=='p']
    words=[w for t in text for w in WORD.findall(t)]; have=collections.Counter(w.lower() for w in words)
    pdf=n(subprocess.run(['pdftotext','-raw',str(D/(x+'.pdf')),'-'],capture_output=True).stdout.decode('utf-8','replace'))
    ends=collections.Counter((a+'-'+b) for a,b in re.findall(r"([^\W\d_]+)-\s*\n\s*([^\W\d_]+)",pdf))   # broken at a line end
    out=[]
    for w in words:
        if w.count('-')!=1 or ends[w]<=0: continue
        ends[w]-=1; a,b=w.split('-')
        if not (a[-1].islower() and b[0].islower()): continue
        j=(a+b).lower(); k=w.lower()
        right='join' if truth[j] and not truth[k] else 'keep' if truth[k] and not truth[j] else 'both' if truth[k] else '?'
        out.append((right,have[j]>0,have[k]>1,have[a.lower()]>0,have[b.lower()]>0,w))
    return x,out
if __name__=='__main__':
    with ProcessPoolExecutor(4) as e: R=list(e.map(one,[p.stem for p in sorted(D.glob('*.pdf'))]))
    A=[(x,)+o for x,out in R for o in out]; t=collections.Counter(o[1] for o in A); print('hyphens at line ends inside a lower-case word:',len(A),dict(t))
    def show(name,f):
        s=[o for o in A if f(o)]; c=collections.Counter(o[1] for o in s); bad=[o[-1] for o in s if o[1]=='keep']
        print(f'{name:75} {len(s):5} join-right {c["join"]:5} wrong {c["keep"]:4} both {c["both"]:3} unknown {c["?"]:4}  wrong: {bad[:14]}')
    show('1 the joined word stands elsewhere in the document',lambda o:o[2])
    show('2 ... and the word with the hyphen does not',lambda o:o[2] and not o[3])
    show('3 not 1, and neither part is a word of the document',lambda o:not o[2] and not o[4] and not o[5])
    show('4 not 1, and one part is no word of the document',lambda o:not o[2] and not o[3] and (not o[4] or not o[5]))
    show('5 not 1, both parts are words of the document',lambda o:not o[2] and o[4] and o[5])
