"""same.py OLD NEW [--fig] FILE...  which converted files differ (dates ignored), and how many lines"""
import sys,subprocess,re,difflib,os
from concurrent.futures import ThreadPoolExecutor
old,new=sys.argv[1:3]; fig='--fig' in sys.argv; files=[f for f in sys.argv[3:] if f!='--fig']; T='/tmp/htpd-work/ev/'
def conv(exe,f,tag):
    o=T+os.path.basename(f)+'.'+tag; r=subprocess.run([exe,'convert',f,'--single','-o',o,'--force','-q','--ocr','off']+([] if fig else ['--figures','off']),capture_output=True)
    if r.returncode: return ['ERROR '+r.stderr.decode()[:200]]
    s=open(o,encoding='utf-8').read(); os.remove(o); return [l for l in s.split('\n') if not re.match(r'generated(_at)?:',l)]
def one(f):
    a,b=conv(old,f,'o'),conv(new,f,'n'); return f,([] if a==b else [l for l in difflib.unified_diff(a,b,lineterm='',n=0) if l[0] in '+-' and l[:3] not in('+++','---')])
with ThreadPoolExecutor(4) as e: R=list(e.map(one,files))
d=[(f,x) for f,x in R if x]; print(len(files),'files,',len(d),'differ')
for f,x in d:
    print('==',f,len(x),'lines')
    for l in x[:14]: print('   ',l[:170])
