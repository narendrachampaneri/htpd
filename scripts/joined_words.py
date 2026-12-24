"""Every word the new program writes in another way than the old one, against the publisher's text of the article.
   joined_words.py OLD NEW FOLDER   (FOLDER: x.pdf and x.xml)"""
import sys,re,collections,unicodedata,subprocess,difflib,tempfile,os
sys.path.insert(0,'/home/user/htpd/tests/bench'); import articles as ar
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
old,new,D=sys.argv[1],sys.argv[2],Path(sys.argv[3]); T=Path(tempfile.mkdtemp(dir='/tmp/htpd-work'))
WORD=re.compile(r"[^\W\d_]+(?:-[^\W\d_]+)*"); n=lambda s: unicodedata.normalize('NFKC',s).replace('\u2010','-').replace('\u2011','-').replace('\u00ad','')
def conv(exe,p,tag):
    o=T/f'{p.stem}.{tag}'; subprocess.run([exe,'convert',str(p),'--single','-o',str(o),'--force','-q','--figures','off','--ocr','off'],check=True)
    return re.sub(r'(?m)^(generated(_at)?:|.*sha256|.*converter_version|date).*$','',o.read_text(encoding='utf-8')).split('\n')
def one(p):
    a,b=conv(old,p,'old'),conv(new,p,'new')
    x=p.with_suffix('.xml'); truth=None
    if x.exists():
        root=ar.ElementTree.fromstring(x.read_bytes()); truth=collections.Counter(WORD.findall(n(' '.join(' '.join(e.itertext()) for e in root)).lower()))
    out=[]; other=0
    if len(a)!=len(b): other=1
    for l,m in zip(a,b):
        if l==m: continue
        if l.replace('-','')!=m.replace('-',''): other+=1; out.append(('OTHER',l[:80],m[:80],l[:3])); continue
        wl,wm=n(l).split(),n(m).split()
        for u,v in zip(wl,wm):
            if u==v: continue
            i=next(k for k,(c,d) in enumerate(zip(u+' ',v+' ')) if c!=d)   # the hyphen that is gone
            L=re.search(r'[^\W\d_]+$',u[:i]).group().lower(); R=re.match(r'[^\W\d_]+',u[i+1:]).group().lower(); j,k=L+R,L+'-'+R
            has=lambda w: truth[w] or any(w in t.split('-') for t in truth if '-' in t) if truth is not None else None
            kk=truth is not None and any(re.search(r'(?:^|-)'+re.escape(k)+r'(?:$|-)',t) for t in truth)
            r='no truth' if truth is None else 'right' if has(j) and not kk else 'wrong' if kk and not has(j) else 'both' if kk else '?'
            out.append((r,j,k,'cell' if ' | ' in l else 'text'))
    return p.stem,out,other
with ThreadPoolExecutor(4) as e: R=list(e.map(one,sorted(D.glob('*.pdf'))))
c=collections.Counter((o[0],o[3]) for _,out,_ in R for o in out); print(len(R),'documents, changed:',sum(bool(o) for _,o,_ in R)); print(dict(c)); print('lines that differ in another way:',sum(o for *_,o in R))
for x,out,_ in R:
    for o in out:
        if o[0] in('wrong','both','?','OTHER'): print(x,o)
free=collections.Counter(o[2]+' ('+o[3]+')' for _,out,_ in R for o in out if o[0]=='no truth')
if free: print('no publisher text:',len(free),'words:',', '.join(f'{k} {v}' for k,v in sorted(free.items())))
