"""Like passages.py, but short paragraphs and list items of a section stand together until a passage is full."""
from passages import *
def passages(bundle, size=70):
    out=[]
    for s in bundle.sections:
        path=' > '.join(bundle.path_titles(s)); buf=[]; n=0; pg=None; ln=None
        def flush():
            nonlocal buf,n,pg,ln
            if buf: out.append(dict(sec=s.id,path=path,page=pg,head='',text='\n'.join(buf),kind='paragraph',line=ln,i=len(out)))
            buf=[]; n=0
        def add(t,b):
            nonlocal n,pg,ln
            k=count_tokens(t)
            if buf and n+k>size and not (buf[-1].rstrip().endswith(':') and n<size*0.6): flush()
            if not buf: pg=b.page; ln=b.line
            buf.append(t); n+=k
        for b in s.blocks:
            if b.kind=='figure': continue
            if b.kind=='paragraph':
                if count_tokens(b.text)<=size: add(b.text,b); continue
                cur=[]; m=0
                for p in SENT.split(b.text):
                    k=count_tokens(p)
                    if cur and m+k>size: add(' '.join(cur),b); cur=[]; m=0
                    cur.append(p); m+=k
                if cur: add(' '.join(cur),b)
                continue
            flush(); table='|' in b.text; rows=b.text.split('\n'); head=rows[0] if table else ''; parts=(rows[1:] or rows) if table else rows; cur=[]; m=0
            for p in parts+[None]:
                k=count_tokens(p) if p is not None else 0
                if cur and (p is None or m+k>size): out.append(dict(sec=s.id,path=path,page=b.page,head=head,text='\n'.join(cur),kind=b.kind,line=b.line,i=len(out))); cur=[]; m=0
                if p is not None: cur.append(p); m+=k
        flush()
    return out
