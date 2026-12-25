"""Checks every link in the Markdown files of the repository: files, folders and headings must exist."""
import re,sys,subprocess,os
root=sys.argv[1]; files=subprocess.run(['git','-C',root,'ls-files','-co','--exclude-standard','*.md'],capture_output=True,text=True).stdout.split('\n'); bad=0; n=0
def slugs(p):
    out=set(); f=False; seen={}
    for l in open(p,encoding='utf-8'):
        if l.startswith('```') or l.startswith('~~~'): f=not f
        m=re.match(r'#{1,6} (.*)',l)
        if m and not f:
            s=re.sub(r'[^\w\- ]','',re.sub(r'\[([^\]]*)\]\([^)]*\)',r'\1',m.group(1)).strip().lower()).replace(' ','-'); k=seen.get(s,0); seen[s]=k+1; out.add(s if k==0 else f'{s}-{k}')
    return out
G='https://github.com/narendrachampaneri/htpd/blob/main/'
for f in files:
    if not f or f.startswith('examples/') or 'tests/data' in f or not os.path.exists(os.path.join(root,f)): continue
    t=open(os.path.join(root,f),encoding='utf-8').read(); t=re.sub(r'(?ms)^(```|~~~|````).*?^\1','',t); t=re.sub(r'`[^`\n]*`(?!\])','',t)
    for l in re.findall(r'\]\(([^)\s]+)\)|href="([^"]+)"|src="([^"]+)"',t):
        l=next(x for x in l if x)
        if l.startswith(G): l='/'+l[len(G):]
        elif re.match(r'(https?:|mailto:)',l): continue
        n+=1; path,_,frag=l.partition('#'); q=os.path.normpath(os.path.join(root,path[1:]) if path.startswith('/') else os.path.join(root,os.path.dirname(f),path)) if path else os.path.join(root,f)
        if not os.path.exists(q): bad+=1; print('MISSING',f,'->',l); continue
        if frag and q.endswith('.md') and frag not in slugs(q): bad+=1; print('NO HEADING',f,'->',l)
print('links',n,'bad',bad)
