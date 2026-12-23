import json,re,sys,collections
from pathlib import Path
sys.path.insert(0,'/home/user/htpd/tests/bench'); import run_bench as rb, articles as ar
R='/home/user/htpd/build/bench/'; A,B=(json.load(open(R+f'art-{v}.json'))['docs'] for v in ('before','now')); W=Path(R+'work')
pol={k:p for k,l,p,f in rb.METRICS}; hid={}
for n in B:
    m=re.search(r'Skipped (\d+) characters of hidden',open(W/(n+'.htpd'),encoding='utf-8',errors='replace').read()); hid[n]=int(m[1]) if m else 0
c=collections.defaultdict(lambda:[0,0,[]])
for n in B:
    for k,p in pol.items():
        if p in ('up','down') and rb.verdict(k,p,A[n].get(k),B[n].get(k))=='worse':
            c[k][0 if hid[n] else 1]+=1; c[k][2].append((n,A[n][k],B[n][k],hid[n]))
for k,(x,y,l) in c.items(): print(f'{k:16} worse in {x} documents with hidden text, {y} without', [z for z in l if not z[3]] if y else '')
for k in ('art_paras_ok','art_cells_ok'):
    print(k,[(n.split('/')[1],a,b,h) for n,a,b,h in c[k][2]])
