"""Source A: takes manuals out of Ubuntu packages. Reads manuals_want.txt; writes dl/a/<id>/a.pdf, dl/a/<id>/copyright, dl/a.tsv."""
import sys, re, gzip, json, subprocess, hashlib, urllib.request, urllib.parse, concurrent.futures as cf, collections, shutil
from pathlib import Path
Q=Path('/tmp/claude-0/s/757132536798/scratchpad/qa'); U=Q/'dl/ubuntu'; OUT=Q/'dl/a'; OUT.mkdir(parents=True,exist_ok=True); DEB=Q/'dl/deb'; DEB.mkdir(exist_ok=True)
want=[]
for l in open(Q/'scripts'/(sys.argv[1] if len(sys.argv)>1 else 'manuals_want.txt'),encoding='utf-8'):
    if l.strip() and not l.startswith('#'): pr,rel,pkg,rx=l.rstrip('\n').split(' ',3); want.append((pr,rel,pkg,rx))
index={}
def pool(rel):
    if rel in index: return index[rel]
    d={}
    for c in ('main','universe','multiverse'):
        name=None; e={}
        with gzip.open(U/f'Packages-{rel}-{c}.gz','rt',encoding='utf-8',errors='replace') as f:
            for l in f:
                if l=='\n':
                    if e.get('Package') and e['Package'] not in d: d[e['Package']]=dict(e,comp=c)
                    e={}
                elif l[0]!=' ' and ':' in l: k,v=l.split(':',1); e[k]=v.strip()
            if e.get('Package') and e['Package'] not in d: d[e['Package']]=dict(e,comp=c)
    index[rel]=d; return d
for r in {w[1] for w in want}: pool(r)
def deb(rel,pkg):
    e=index[rel].get(pkg)
    if not e: return None,None
    p=DEB/Path(e['Filename']).name
    if not p.exists() or hashlib.sha256(p.read_bytes()).hexdigest()!=e['SHA256']:
        req=urllib.request.urlopen('http://archive.ubuntu.com/ubuntu/'+urllib.parse.quote(e['Filename']),timeout=300); d=req.read()
        if hashlib.sha256(d).hexdigest()!=e['SHA256']: raise ValueError('wrong checksum')
        p.write_bytes(d)
    return p,e
def files(p):
    r=subprocess.run(['dpkg-deb','-c',str(p)],capture_output=True,text=True,errors='replace'); out=[]
    for l in r.stdout.split('\n'):
        a=l.split(None,5)
        if len(a)==6: out.append((a[0],a[5]))
    return out
def take(p,name):
    a=subprocess.Popen(['dpkg-deb','--fsys-tarfile',str(p)],stdout=subprocess.PIPE); r=subprocess.run(['tar','-xO','--no-wildcards',name],stdin=a.stdout,capture_output=True); a.stdout.close(); a.wait(); return r.stdout
def one(job):
    (rel,pkg),ws=job; res=[]
    try:
        p,e=deb(rel,pkg)
        if not p: return [(w,'no package') for w in ws]
        fs=files(p); names=[(m,n) for m,n in fs]
        cop=b''
        for m,n in names:
            if n.split(' -> ')[0].endswith(f'/doc/{pkg}/copyright') and m[0]=='-': cop=take(p,n)
        for w in ws:
            c=[n for m,n in names if m[0]=='-' and re.search(w[3]+r'(\.gz)?$',n,re.I)]
            if not c: res.append((w,'no file: '+'; '.join(n for m,n in names if '.pdf' in n.lower())[:200])); continue
            n=sorted(c,key=len)[0]; d=take(p,n)
            if n.endswith('.gz'): d=gzip.decompress(d)
            stem=re.sub(r'\.pdf(\.gz)?$','',n.split('/')[-1],flags=re.I); i='a-'+w[0]+('' if stem.lower() in (w[0].lower(),'manual') else '-'+re.sub(r'[^A-Za-z0-9]+','-',stem).strip('-'))
            i=i[:60]; o=OUT/i; o.mkdir(exist_ok=True); (o/'a.pdf').write_bytes(d); (o/'copyright').write_bytes(cop)
            res.append((w,dict(id=i,project=w[0],release=rel,package=pkg,version=e['Version'],component=e['comp'],url='http://archive.ubuntu.com/ubuntu/'+e['Filename'],file=n.lstrip('.'),sha256=hashlib.sha256(d).hexdigest(),bytes=len(d),source=e.get('Source',pkg).split()[0],homepage=e.get('Homepage',''),copyright=len(cop))))
        p.unlink()
    except Exception as x: res+=[(w,'error '+repr(x)[:200]) for w in ws]
    return res
jobs=collections.defaultdict(list)
for w in want: jobs[(w[1],w[2])].append(w)
have={}
f=Q/'dl/a.jsonl'
if f.exists(): have={(d['release'],d['package'],d['file']):d for d in map(json.loads,open(f,encoding='utf-8'))}
with cf.ThreadPoolExecutor(4) as ex, open(f,'a',encoding='utf-8') as g:
    for r in ex.map(one,jobs.items()):
        for w,x in r:
            if isinstance(x,str): print('MISSING',w,x)
            elif (x['release'],x['package'],x['file']) not in have: g.write(json.dumps(x,ensure_ascii=False)+'\n'); g.flush()
print('manuals',sum(1 for _ in open(f,encoding='utf-8')))
