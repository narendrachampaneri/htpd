import json,subprocess,os,sys,re,unicodedata,concurrent.futures as cf
S='/tmp/claude-0/s/757132536798/scratchpad/'; T=S+'ab/'; F='/home/user/htpd/build/articles/test/'; key={k:v for k,v in json.load(open(T+'key/gaps.json')).items() if v}; model,tag=sys.argv[1:3]
for n in key:
    if not os.path.exists(T+f'tab2/{n}.htpd'): subprocess.run(['/home/user/htpd/build/htpd','convert',F+n+'.pdf','--single','--figures','off','-o',T+f'tab2/{n}.htpd','--force','-q'],check=True)
def job(a):
    n,arm=a; p=T+f'log/gap-{tag}-{arm}-{n}.json'
    text=open(T+f'tab2/{n}.'+('app.txt' if arm=='A' else 'htpd'),encoding='utf-8',newline='').read()
    q='\n'.join(f'{i}. "... {c["left"]} [GAP] {c["right"]} ..."' for i,c in enumerate(key[n],1))
    pr=f'''<document name="article.{'pdf' if arm=='A' else 'htpd'}">\n{text}\n</document>\n\nEach line below is a piece of a sentence from the document in this message; one value was taken out ([GAP]). Which value stands there in the document? Use nothing from your memory. Write exactly one line for each, and nothing else:
number | the value with its signs and unit, as it should stand in the article

{q}
'''
    d=T+f'run/gap-{tag}-{arm}-{n}'; os.makedirs(d,exist_ok=True); env={k:v for k,v in os.environ.items() if k!='CLAUDE_CODE_SESSION_ID'}; env['DISABLE_PROMPT_CACHING']='1'
    r=subprocess.run(['timeout','170','claude','-p','--model',model,'--effort','medium','--setting-sources','project','--output-format','json','--tools',''],input=pr,capture_output=True,text=True,cwd=d,env=env)
    j=json.loads(r.stdout); j=j[-1] if isinstance(j,list) else j; json.dump(j,open(p,'w'),ensure_ascii=False); return j['total_cost_usd']
with cf.ThreadPoolExecutor(5) as e: print('cost',round(sum(e.map(job,[(n,a) for n in key for a in 'AD'])),2))
def nz(s): s=unicodedata.normalize('NFKC',s); return re.sub(r'\s','',re.sub(r'[−–—‐‑]','-',s)).replace('µ','μ').strip('.,;|"')
for arm in 'AD':
    ok=0;tot=0;bad=[]
    for n,cs in key.items():
        r=json.load(open(T+f'log/gap-{tag}-{arm}-{n}.json'))['result']; ans={int(m[1]):m[2] for m in re.finditer(r'^\W*(\d+)\s*[|.:)]\s*(.*?)\s*\|?$',r,re.M)}
        for i,c in enumerate(cs,1):
            tot+=1; g=nz(ans.get(i,''))==nz(c['answer']); ok+=g
            if not g: bad.append((n,i,c['answer'],ans.get(i,'')))
    print(f'== {tag} {arm}: right {ok} of {tot}'); [print('   ',b) for b in bad]
