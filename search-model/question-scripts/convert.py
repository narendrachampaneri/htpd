"""Converts dl/<kind>/<id>/a.pdf to docs/<id>.htpd, two at a time, and keeps one line of numbers per document (docs.jsonl). Can be started again."""
import sys, re, json, subprocess, time, hashlib, collections, concurrent.futures as cf, os, threading
from pathlib import Path
Q=Path('/tmp/claude-0/s/757132536798/scratchpad/qa'); BIN=Q/'work/bin/htpd'; OUT=Q/'docs'; REC=Q/'work/docs.jsonl'
sys.path.insert(0,str(Q/'scripts')); from textstats import stats
done={}
if REC.exists():
    for l in open(REC,encoding='utf-8'):
        d=json.loads(l); done[d['id']]=d
jobs=[]
for l in sys.stdin:
    if l.strip(): i,p=l.rstrip('\n').split('\t'); jobs.append((i,p)) if i not in done else None
lock=threading.Lock()
def one(j):
    i,p=j; o=OUT/(i+'.htpd'); t=time.time(); r=dict(id=i,pdf=p)
    try:
        x=subprocess.run([str(BIN),'convert',p,'--single','--figures','off','--ocr','off','-o',str(o),'--force','-q'],capture_output=True,text=True,errors='replace',timeout=600)
        r['exit']=x.returncode
        if x.returncode or not o.exists(): r['error']=x.stderr[-300:]
        else: r.update(stats(o))
    except subprocess.TimeoutExpired: r['exit']=-1; r['error']='timeout'
    except Exception as e: r['exit']=-2; r['error']=repr(e)[:300]
    r['seconds']=round(time.time()-t,2)
    with lock, open(REC,'a',encoding='utf-8') as g: g.write(json.dumps(r,ensure_ascii=False)+'\n')
    return r
n=bad=0
with cf.ThreadPoolExecutor(2) as ex:
    for r in ex.map(one,jobs):
        n+=1; bad+='error' in r
print('converted',n,'failed',bad)
