"""Random PDFs from the public Common Crawl PDF corpus, read out of the remote zips by range requests. Seeded."""
import sys, io, random, zipfile, urllib.request, concurrent.futures as cf, threading
from pathlib import Path
B="https://digitalcorpora.s3.amazonaws.com/corpora/files/CC-MAIN-2021-31-PDF-UNTRUNCATED/zipfiles/"
out=Path(sys.argv[1]); per=int(sys.argv[2]); zips=sys.argv[3:]
class R(io.RawIOBase):
    def __init__(s,u):
        s.u=u; s.p=0
        with urllib.request.urlopen(urllib.request.Request(u,method="HEAD"),timeout=30) as r: s.n=int(r.headers["Content-Length"])
    def seekable(s): return True
    def readable(s): return True
    def tell(s): return s.p
    def seek(s,o,w=0): s.p=o if w==0 else s.p+o if w==1 else s.n+o; return s.p
    def read(s,n=-1):
        if n<0: n=s.n-s.p
        if n==0 or s.p>=s.n: return b""
        e=min(s.p+n,s.n)-1
        with urllib.request.urlopen(urllib.request.Request(s.u,headers={"Range":f"bytes={s.p}-{e}"}),timeout=60) as r: d=r.read()
        s.p+=len(d); return d
    def readinto(s,b): d=s.read(len(b)); b[:len(d)]=d; return len(d)
def one(z):
    try:
        raw=R(B+z); zf=zipfile.ZipFile(io.BufferedReader(raw,1<<18)); m=[i for i in zf.infolist() if i.filename.lower().endswith(".pdf") and 8000<i.file_size<6_000_000]
        rng=random.Random("w1"+z); got=0
        for i in rng.sample(m,min(per,len(m))):
            d=out/Path(i.filename).stem; d.mkdir(parents=True,exist_ok=True); (d/"a.pdf").write_bytes(zf.read(i)); got+=1
        return z,got
    except Exception as e: return z,repr(e)[:120]
with cf.ThreadPoolExecutor(len(zips)) as ex: [print(*r) for r in ex.map(one,zips)]
