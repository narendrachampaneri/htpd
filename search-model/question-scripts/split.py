"""Final list of documents and the split BLIND / TRAIN, by fixed seeds, before any question is written. Writes split.json. Prints counts only."""
import json, random, re, sys, collections, hashlib
from pathlib import Path
Q=Path('/tmp/claude-0/s/757132536798/scratchpad/qa'); SEED='htpd-qa-split-1'
sys.path.insert(0,str(Q/'scripts')); from textstats import body
st={}
for l in open(Q/'work/docs.jsonl',encoding='utf-8'): d=json.loads(l); st[d['id']]=d
GROUP={'slepc':'petsc','snek':'altos'}   # same authors, shared text
why=collections.Counter()
def good(d,lo,hi,en):
    if 'error' in d: return 'not converted'
    if not lo<=d['pages']<=hi: return 'pages'
    if d['words']<1500: return 'fewer than 1500 words'
    if d['english']<en or d['other']>=0.04: return 'not English'
    if d['odd']>0.004: return 'text layer without the right codes'
    if d['single']>0.25: return 'text in single letters'
    if d['blanks']/d['pages']>3 and d['id'][0]=='w': return 'form'
    return ''
def text(i): return re.findall(r'[^\W_]+',re.sub(r'<!--.*?-->',' ',body(Q/'docs'/(i+'.htpd'))[1],flags=re.S).lower())
def shingles(i):
    w=text(i); return {hash(' '.join(w[k:k+8])) for k in range(len(w)-7)}
A=[json.loads(l) for l in open(Q/'dl/a.jsonl',encoding='utf-8')]; B=[json.loads(l) for l in open(Q/'dl/w.jsonl',encoding='utf-8')]; B.sort(key=lambda d:d['order'])
a=[]; b=[]; c=[]; drop={}
for d in A:
    r=good(st[d['id']],6,1500,0.17)
    if r: drop[d['id']]=r
    else: a.append((d['id'],GROUP.get(d['project'],d['project'])))
site=collections.Counter()
for d in B:
    if 'error' in d: drop[d['id']]='not fetched: '+d['error'][:40]; continue
    if len(b)>=220: break
    r=good(st[d['id']],6,300,0.17)
    if not r and site[d['site']]>=2: r='third of its web site'
    if r: drop[d['id']]=r
    else: b.append(d['id']); site[d['site']]+=1
for i,d in st.items():
    if i.startswith('c-'):
        r=good(d,1,1500,0.12)
        if r: drop[i]=r
        else: c.append(i)
rng=random.Random(SEED); pro=sorted({g for _,g in a}); rng.shuffle(pro); by=collections.defaultdict(list)
for i,g in a: by[g].append(i)
blind=[]
for g in pro:
    if len(blind)+len(by[g])<=24: blind+=by[g]
    if len(blind)==24: break
nb=sorted(b); bb=rng.sample(nb,16); blind+=bb
train=[i for i,_ in a if i not in blind]+[i for i in b if i not in blind]+c
# near copies: 8-word sequences shared with a BLIND document, without those that stand in four or more documents (licences and other fixed texts)
S={i:shingles(i) for i in blind+train}; df=collections.Counter(h for s in S.values() for h in s); common={h for h,n in df.items() if n>=4}
title=lambda i:{w for w in re.findall(r'[a-z0-9]{3,}',st[i]['title'].lower())}-{'the','and','for','manual','guide','user','users','reference','version','report'}
near=[]
for x in blind:
    sx=S[x]-common
    for y in train:
        k=len(sx&S[y]); m=min(len(S[x]-common),len(S[y]-common)) or 1; tx,ty=title(x),title(y); tj=len(tx&ty)/max(1,len(tx|ty))
        if k/m>=0.02 or (k>=60 and k/m>=0.005) or (tj>=0.6 and len(tx&ty)>=2): near.append((x,y,k,round(k/m,4),round(tj,2)))
out={y for _,y,*_ in near}
for y in out: drop[y]='near copy of a BLIND document'
train=[i for i in train if i not in out]
json.dump(dict(seed=SEED,blind=sorted(blind),train=sorted(train),dropped=drop,near=[dict(train=y,shared=k,share=s,title=t) for _,y,k,s,t in near]),open(Q/'split.json','w'),indent=1)
kind=lambda l:dict(collections.Counter(i[0] for i in l))
print('accepted: manuals',len(a),'wild',len(b),'articles and training manuals',len(c)); print('BLIND',kind(blind),'TRAIN',kind(train)); print('dropped',collections.Counter((i[0],r) for i,r in drop.items())); print('near copies dropped from TRAIN:',[(d['train'],d['shared'],d['share'],d['title']) for d in json.load(open(Q/'split.json'))['near']])
