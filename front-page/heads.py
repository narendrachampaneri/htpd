"""heads.py OLD NEW PDFS...: which headings differ between two programs."""
import subprocess,sys,re,difflib,os
from concurrent.futures import ThreadPoolExecutor
old,new,*pdfs=sys.argv[1:]
def run(prog,pdf):
    r=None
    if True:
        out=f'/tmp/claude-0/s/757132536798/scratchpad/chk/h_{os.getpid()}_{abs(hash((prog,pdf)))}.htpd'
        r=subprocess.run([prog,'convert',pdf,'--single','-o',out,'--quiet','--ocr','off','--force'],capture_output=True); s=open(out,encoding='utf-8').read() if r.returncode==0 else 'FAILED'; 
        if os.path.exists(out): os.remove(out)
        return s
    return r.stdout.decode()
def one(pdf):
    a,b=run(old,pdf),run(new,pdf); strip=lambda s: re.sub(r'at: \S+','',s)
    ha=[re.sub(r'\[S\d+\] ','',l) for l in a.splitlines() if re.match(r'#+ \[S',l)]; hb=[re.sub(r'\[S\d+\] ','',l) for l in b.splitlines() if re.match(r'#+ \[S',l)]
    d=[l for l in difflib.unified_diff(ha,hb,lineterm='',n=0) if l[0] in '+-' and l[:3] not in('+++','---')]
    return pdf,strip(a)==strip(b),len(ha),len(hb),d
with ThreadPoolExecutor(4) as ex: R=list(ex.map(one,pdfs))
print(len(R),'documents,',sum(r[1] for r in R),'the same byte for byte')
for pdf,same,na,nb,d in R:
    if not same: print('==',os.path.basename(pdf),na,'->',nb); [print('   ',x[:130]) for x in d[:14]]; len(d)>14 and print('    ...',len(d))
