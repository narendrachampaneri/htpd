"""Converts the documents again with the program given; those without a PDF here are copied. Prints counts only."""
import json,subprocess,sys,shutil
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
W=sys.argv[1]; s=json.load(open('split.json')); P={p.parent.name:p for p in Path('dl').glob('[aw]/*/*.pdf')}
O=Path('docs_new'); O.mkdir(exist_ok=True); N=Path('../nn/ndocs_new'); N.mkdir(exist_ok=True)
E={p.stem:p for p in Path('/home/user/htpd/eval/docs').glob('*.pdf')}; A={p.stem:p for p in Path('/home/user/htpd/build/articles/dev').glob('*.pdf')}
def src(i): return P.get(i) or E.get(i.split('-',1)[-1]) or A.get(i.split('-',1)[-1]) or E.get(i) or A.get(i)
jobs=[(i,src(i),O/f'{i}.htpd',Path('docs')/f'{i}.htpd') for i in s['train']+s['blind']]+[(p.stem,E.get(p.stem),N/p.name,p) for p in Path('../nn/ndocs').glob('*.htpd')]
def one(j):
    i,f,o,old=j
    if f:
        r=subprocess.run([W,'convert',str(f),'--single','--figures','off','--ocr','off','-o',str(o),'--force','-q'],capture_output=True,text=True)
        if r.returncode==0: return 'new'
        shutil.copy(old,o); return 'failed: '+i
    if old.exists(): shutil.copy(old,o); return 'copied'
    return 'missing'
with ThreadPoolExecutor(2) as pool: R=list(pool.map(one,jobs))
from collections import Counter; print(Counter(R))
