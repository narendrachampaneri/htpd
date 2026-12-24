# "Only the parts that HTPD picks": the reader's own output for one question is pasted into a chat without tools.
import json,subprocess,os,sys,concurrent.futures as cf,time
S='/tmp/claude-0/s/757132536798/scratchpad/'; T=S+'ab/'; key=json.load(open(T+'key/key.json'))['manual']; model,tag=sys.argv[1:3]
R=['python3','-I',T+'plugin/skills/htpd/scripts/htpd.py','ask',T+'doc/riscv-debug.htpd']
def job(x):
    t=time.time(); p=subprocess.run(R+[x['question'],'--context'],capture_output=True,text=True).stdout; dt=time.time()-t
    pr=f'''<document name="riscv-debug.htpd, the parts for this question">\n{p}\n</document>\n\nAnswer the question below from the document in this message only. Use nothing from your memory. If it does not hold the answer, write: Not in the document.\n\nWrite exactly one line, and nothing else:\nshort answer with the exact values, units and names | page(s)\n\nQuestion: {x['question']}\n'''
    d=T+f'run/pack-{tag}-{x["n"]}'; os.makedirs(d,exist_ok=True); env={k:v for k,v in os.environ.items() if k!='CLAUDE_CODE_SESSION_ID'}; env['DISABLE_PROMPT_CACHING']='1'
    r=subprocess.run(['timeout','120','claude','-p','--model',model,'--effort','medium','--setting-sources','project','--output-format','json','--tools',''],input=pr,capture_output=True,text=True,cwd=d,env=env)
    j=json.loads(r.stdout); j=j[-1] if isinstance(j,list) else j; u=j['usage']
    return x,p,dt,j['result'],j['duration_ms']/1000,u['input_tokens']+u['cache_read_input_tokens']+u['cache_creation_input_tokens'],j['total_cost_usd']
with cf.ThreadPoolExecutor(5) as e: res=list(e.map(job,key))
json.dump([(x['n'],r,s,t,c,len(p),dt) for x,p,dt,r,s,t,c in res],open(T+f'log/pack-{tag}.json','w'))
for x,p,dt,r,s,t,c in res: print(f"[{x['n']}] {t:6} tokens {s:4.1f} s reader {dt:.2f} s | KEY {str(x['answer'])[:70]} | SAID {r[:150]!r}")
n=len(res); print(tag,'mean tokens',sum(r[5] for r in res)//n,'mean seconds',round(sum(r[4] for r in res)/n,1),'cost all',round(sum(r[6] for r in res),3))
