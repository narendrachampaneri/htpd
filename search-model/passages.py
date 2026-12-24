"""Passages of an .htpd file: short pieces that can stand alone (some sentences, some table rows with their head)."""
import sys, re
sys.path.insert(0,'/home/user/htpd/reader'); sys.path.insert(0,'/home/user/htpd')
from htpd_reader import open_bundle
from htpd_reader.tokens import count_tokens
from eval.questions import norm
SENT=re.compile(r'(?<=[.!?;:])\s+(?=[A-Z0-9“"(•\-])')
def passages(bundle, size=70):
    out=[]
    for s in bundle.sections:
        path=' > '.join(bundle.path_titles(s))
        for b in s.blocks:
            if b.kind=='figure': continue
            if b.kind=='paragraph' or '|' not in b.text:
                parts=b.text.split('\n') if b.kind!='paragraph' else SENT.split(b.text); sep='\n' if b.kind!='paragraph' else ' '; head=''
            else:
                rows=b.text.split('\n'); head=rows[0]; parts=rows[1:] or rows; sep='\n'
            cur=[]; n=0
            def put():
                if cur: out.append(dict(sec=s.id,path=path,page=b.page,head=head,text=sep.join(cur),kind=b.kind,line=b.line,i=len(out)))
            for p in parts:
                k=count_tokens(p)
                if cur and n+k>size: put(); cur=[]; n=0
                cur.append(p); n+=k
            put()
    return out
