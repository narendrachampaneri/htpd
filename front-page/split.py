"""Moves the inner rules of docs/CONVERTER.md into docs/INTERNALS.md. No sentence is lost: checked at the end."""
import re,sys
root=sys.argv[1]; p=root+'/docs/CONVERTER.md'; src=open(p,encoding='utf-8').read(); L=src.split('\n')
parts=[]; fence=None; cur=['',[]]
for l in L:
    m=re.match(r'(`{3,})',l)
    if m: fence=None if fence and l.startswith(fence) and l.strip()==fence else (fence or m.group(1))
    if not fence and not m and re.match(r'#{1,3} ',l): parts.append(cur); cur=[l,[]]
    cur[1].append(l)
parts.append(cur); parts=[(h,'\n'.join(b)) for h,b in parts if b]; d=dict(parts); assert len(d)==len(parts)
inner=['## How it works','### OCR','### Figures','### Tagged PDFs','### Tables','### Styles and producers','### Reading order','### Signs with a wrong code','### Words broken at the end of a line','### The Markdown form','## What was tested']
assert all(h in d for h in inner),[h for h in inner if h not in d]
def slug(t): return re.sub(r'[^\w\- ]','',t.lower()).replace(' ','-')
names=[h.lstrip('# ') for h in inner]
def link(t,here):      # "Tables" in quotes becomes a link to its place
    for n in names:
        to=('' if here else 'INTERNALS.md')+'#'+slug(n)
        t=re.sub(r'\(?"%s" (?:above|below)'%re.escape(n),lambda m:('(' if m.group(0)[0]=='(' else '')+f'[{n}]({to})',t)
        t=re.sub(r'(?<=[sS]ee )"%s"'%re.escape(n),f'[{n}]({to})',t); t=re.sub(r'(?<=rules in )"%s"'%re.escape(n),f'[{n}]({to})',t)
    return t
user=[(h,b) for h,b in parts if h not in inner]; out='\n'.join(link(b,False) for h,b in user)
head='''# How the converter works

The steps of `htpd convert`, the rules behind each of them, and what was tested. To use the
converter you do not need this page: [`CONVERTER.md`](CONVERTER.md) is enough. The files it
writes are described in [`FORMAT.md`](FORMAT.md).

'''
ins=head+'\n'.join(link(d[h] if h.startswith('## ') else d[h][1:],True) for h in inner)
open(p,'w',encoding='utf-8').write(re.sub(r'\n{3,}','\n\n',out)); open(root+'/docs/INTERNALS.md','w',encoding='utf-8').write(re.sub(r'\n{3,}','\n\n',ins).rstrip('\n')+'\n')
w=lambda t: sorted(re.findall(r'[A-Za-z0-9]+',t)); from collections import Counter
a=Counter(w(src)); b=Counter(w(out+ins[len(head):])); lost=a-b; print('words before',sum(a.values()),'after',sum(b.values()),'lost',dict(lost),'more',sum((b-a).values()))
print('user part',len(out.split()),'inner part',len(ins.split()))
