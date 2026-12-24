"""Source B, step 2: reads the PDFs picked by pick_wild.py out of the remote zips by range requests, in the picked order, at most 2 per web site."""
import sys, io, json, zipfile, hashlib, urllib.request, concurrent.futures as cf, threading, collections, time
from pathlib import Path
Q=Path('/tmp/claude-0/s/757132536798/scratchpad/qa'); OUT=Q/'dl/w'; OUT.mkdir(parents=True,exist_ok=True); REC=Q/'dl/w.jsonl'
B="https://digitalcorpora.s3.amazonaws.com/corpora/files/CC-MAIN-2021-31-PDF-UNTRUNCATED/zipfiles/"; TO=int(sys.argv[1])
class R(io.RawIOBase):
    def __init__(s,u):
        s.u=u; s.p=0
        with urllib.request.urlopen(urllib.request.Request(u,method="HEAD"),timeout=60) as r: s.n=int(r.headers["Content-Length"])
    def seekable(s): return True
    def readable(s): return True
    def tell(s): return s.p
    def seek(s,o,w=0): s.p=o if w==0 else s.p+o if w==1 else s.n+o; return s.p
    def read(s,n=-1):
        if n<0: n=s.n-s.p
        if n==0 or s.p>=s.n: return b""
        e=min(s.p+n,s.n)-1
        for k in range(4):
            try:
                with urllib.request.urlopen(urllib.request.Request(s.u,headers={"Range":f"bytes={s.p}-{e}"}),timeout=90) as r: d=r.read()
                break
            except Exception:
                if k==3: raise
                time.sleep(2*(k+1))
        s.p+=len(d); return d
    def readinto(s,b): d=s.read(len(b)); b[:len(d)]=d; return len(d)
have={}
if REC.exists():
    for l in open(REC,encoding='utf-8'): d=json.loads(l); have[d['file']]=d
per=collections.Counter(); jobs=[]
for l in open(Q/'dl/wild_order.jsonl',encoding='utf-8'):
    d=json.loads(l)
    if per[d['site']]>=2: continue
    per[d['site']]+=1
    if len(jobs)>=TO: break
    jobs.append(d)
jobs=[d for d in jobs if d['file'] not in have]; lock=threading.Lock()
def one(d):
    z=d['file'][:4]; k=int(z)//1000*1000; r=dict(d); i='w-'+d['file'][:-4]; r['id']=i
    try:
        zf=zipfile.ZipFile(io.BufferedReader(R(f"{B}{k:04d}-{k+999:04d}/{z}.zip"),1<<18)); m=[x for x in zf.infolist() if x.filename.split('/')[-1]==d['file']]
        if not m: r['error']='not in the zip'
        elif m[0].file_size>25_000_000: r['error']='larger than 25 MB'
        else:
            b=zf.read(m[0]); (OUT/i).mkdir(exist_ok=True); (OUT/i/'a.pdf').write_bytes(b); r.update(bytes=len(b),sha256=hashlib.sha256(b).hexdigest())
    except Exception as e: r['error']=repr(e)[:200]
    with lock, open(REC,'a',encoding='utf-8') as g: g.write(json.dumps(r)+'\n')
    return r
with cf.ThreadPoolExecutor(8) as ex: res=list(ex.map(one,jobs))
print('fetched',sum('error' not in r for r in res),'failed',collections.Counter(r['error'][:60] for r in res if 'error' in r))
