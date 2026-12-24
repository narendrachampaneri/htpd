import json,subprocess,os,sys,concurrent.futures as cf
S='/tmp/claude-0/s/757132536798/scratchpad/'; T=S+'ab/'; F='/home/user/htpd/build/articles/test/'
key=json.load(open(T+'key/tables.json')); arms=sys.argv[1]; model=sys.argv[2]; tag=sys.argv[3]
os.makedirs(T+'tab',exist_ok=True)
if not os.path.exists(T+'tab/done'):
    code='''
import pypdfium2 as p,sys
for n in sys.argv[2:]:
    d=p.PdfDocument(sys.argv[1]+n+'.pdf'); s=[x.get_textpage().get_text_range() for x in d]
    open('%stab/'+n+'.app.txt','w',encoding='utf-8',newline='').write('\\n'.join(t if t.endswith('\\n') else t+'\\n' for t in s))
'''%T
    subprocess.run([S+'venv/bin/python','-I','-c',code,F,*key],check=True)
    for n in key: subprocess.run(['/home/user/htpd/build/htpd','convert',F+n+'.pdf','--single','--figures','off','-o',T+f'tab/{n}.htpd','--force','-q'],check=True)
    open(T+'tab/done','w').close()
def ask(n):
    q='\n'.join(f'{i}. {c["table"]} ("{c["caption"]}"): which value stands in the row "{c["row"]}" in the column "{c["col"]}"?' for i,c in enumerate(key[n],1))
    return f'''Answer the {len(key[n])} questions below from the document in this message only. Use nothing from your memory. If the document does not hold the answer, write: Not in the document.

Write exactly one line for each question, and nothing else:
number | the value exactly as it stands in the cell

Questions (a " > " in a column name separates the lines of the table head):
{q}
'''
def job(a):
    n,arm=a; doc,name=(T+f'tab/{n}.app.txt','article.pdf') if arm=='A' else (T+f'tab/{n}.htpd','article.htpd')
    text=open(doc,encoding='utf-8',newline='').read(); d=T+f'run/tab-{tag}-{arm}-{n}'; os.makedirs(d,exist_ok=True)
    env={k:v for k,v in os.environ.items() if k!='CLAUDE_CODE_SESSION_ID'}; env['DISABLE_PROMPT_CACHING']='1'
    r=subprocess.run(['timeout','170','claude','-p','--model',model,'--effort','medium','--setting-sources','project','--output-format','json','--tools',''],input=f'<document name="{name}">\n{text}\n</document>\n\n'+ask(n),capture_output=True,text=True,cwd=d,env=env)
    try: j=json.loads(r.stdout)
    except ValueError: return n,arm,None
    j=j[-1] if isinstance(j,list) else j
    json.dump(j,open(T+f'log/tab-{tag}-{arm}-{n}.json','w'),ensure_ascii=False); return n,arm,(round(j['duration_ms']/1000,1),j['usage']['input_tokens']+j['usage']['cache_read_input_tokens']+j['usage']['cache_creation_input_tokens'],round(j['total_cost_usd'],3))
with cf.ThreadPoolExecutor(7) as e:
    res=list(e.map(job,[(n,a) for n in key for a in arms]))
for a in arms:
    ok=[r[2] for r in res if r[1]==a and r[2]]; print(a,model,'answered',len(ok),'of',len(key),'time',round(sum(x[0] for x in ok),1),'s tokens',sum(x[1] for x in ok),'cost',round(sum(x[2] for x in ok),2))
