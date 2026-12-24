"""Shared parts of the question maker: pieces of documents, runs of `claude -p` with a cost ledger, checks of every question."""
import sys, os, json, re, random, subprocess, time, threading, collections, unicodedata, fcntl
from pathlib import Path
Q=Path('/tmp/claude-0/s/757132536798/scratchpad/qa'); W=Q/'work'; LEDGER=W/'costs.jsonl'; BUDGET=9.0
sys.dont_write_bytecode=True
sys.path.insert(0,'/home/user/htpd/reader'); sys.path.insert(0,'/home/user/htpd')
from htpd_reader.tokens import plain_words, STOPWORDS, count_tokens
from htpd_reader.retriever import stem
from eval.questions import norm
def split(): return json.load(open(Q/'split.json',encoding='utf-8'))
def docs():
    r={}
    for l in open(W/'docs.jsonl',encoding='utf-8'): d=json.loads(l); r[d['id']]=d
    return r
_c={}
def passages_of(i):
    if i not in _c:
        if len(_c)>30: _c.pop(next(iter(_c)))
        _c[i]=json.load(open(W/'passages'/(i+'.json'),encoding='utf-8'))
    return _c[i]
# --- pieces ---
HARD=re.compile(r'^a-(altos|aprx|avr|openocd|sdcc|verilator|mcu8051|imx|gputils|ngspice|yosys|circuit|dpic|kicad|linsmith|pcb|alliance|nut|apcupsd|hackrf|rtklib|limesuite|gpredict|freedv|gpsbabel|gpsman|w1retap|expeyes|simh|xflr5|direwolf|linuxcnc|xenomai|tboot|trousers|dtc|libusbtc08|pythonprop|opencsd|cardpeek|brewtarget|goldencheetah|snek|swupdate|gutenprint|foo2zjs|dlt|getdp|gmsh|elmer|code-saturne|therion|survex|splash|postscriptbarcode|invesalius|dvdisaster)')
def how_many(i,t):
    n=2
    for lim in (14000,28000,56000,110000,200000,320000,500000): n+=t>lim
    if HARD.search(i): n=round(n*1.4)
    return min(14,n)
def pieces(i,n,seed,size=(3000,5000)):
    """n pieces of a document: consecutive passages, spread over the whole document, seeded."""
    ps=[p for p in passages_of(i) if p['junk']!=1]; tot=sum(p['n']+4 for p in ps); rng=random.Random(f'{seed}/{i}'); out=[]; cum=[]; s=0
    for p in ps: cum.append(s); s+=p['n']+4
    for k in range(n):
        lo,hi=tot*k/n,tot*(k+1)/n; want=min(hi-lo,rng.uniform(*size)); start=lo+rng.random()*(hi-lo-want); part=[p for p,c in zip(ps,cum) if start<=c<start+want]
        if part and sum(p['n'] for p in part if not p['junk'])>250: out.append([p['i'] for p in part])
    rng.shuffle(out); return out
def show(i,ids):
    """The text of a piece for the prompt."""
    ps=passages_of(i); out=[]; last=None; head=None
    for j in ids:
        p=ps[j]; path=' > '.join(x[:90] for x in p['path'].split(' > ')[1:][-3:]) or '-'
        if path!=last: out.append('## '+path); last=path; head=None
        if p['head'] and p['head']!=head: out.append('(columns: '+p['head'][:300]+')')
        head=p['head']; out.append(f"[{j}] "+p['text'].strip())
    return '\n'.join(out)
# --- claude ---
lock=threading.Lock()
def spent():
    if not LEDGER.exists(): return 0.0
    return sum(json.loads(l)['cost'] for l in open(LEDGER,encoding='utf-8') if l.strip())
class Budget(Exception): pass
_running=[0.0]
def ask(prompt,model,what,reserve=0.05):
    """One run of the command line. Returns (text, cost, error)."""
    with lock:
        s=spent()
        if s+reserve>BUDGET: raise Budget(f'{s:.3f} dollars used')
    env={k:v for k,v in os.environ.items() if k!='CLAUDE_CODE_SESSION_ID'}; env['DISABLE_PROMPT_CACHING']='1'; t=time.time(); err=''; txt=''; cost=0.0; u={}
    try:
        r=subprocess.run(['timeout','200','claude','-p','--model',model,'--effort','low','--setting-sources','project','--tools','','--output-format','json'],input=prompt,capture_output=True,text=True,env=env,cwd=str(W/'empty'),timeout=230)
        d=json.loads(r.stdout); cost=float(d.get('total_cost_usd') or 0); u=d.get('usage') or {}; txt=d.get('result') or ''
        if d.get('is_error') or d.get('subtype')!='success': err=f"{d.get('subtype')} {d.get('api_error_status')} {txt[:150]}"
        elif d.get('stop_reason')=='refusal': err='refusal'
    except Exception as e: err=repr(e)[:200]
    with lock, open(LEDGER,'a',encoding='utf-8') as g: g.write(json.dumps(dict(t=round(time.time()),what=what,model=model,cost=cost,inp=u.get('input_tokens',0),out=u.get('output_tokens',0),sec=round(time.time()-t,1),err=err))+'\n')
    return txt,cost,err
def json_lines(t):
    good=[]; bad=0
    for l in t.split('\n'):
        l=l.strip().rstrip(',')
        if not l.startswith('{'): continue
        try: d=json.loads(l)
        except ValueError:
            try: d=json.loads(re.sub(r'\\(?![\\"/bfnrtu])',r'\\\\',l))
            except ValueError: bad+=1; continue
        if isinstance(d,dict): good.append(d)
        else: bad+=1
    return good,bad
# --- checks ---
FUNC=set("""a an and are as at be by can do does for from has have how i if in is it its of on or that the this to was what when where which who why will with
about after again all also am any another because been before being between both but could did doing done each else even ever every get gets getting give given gives go goes going got had her here him his how's i'm into isn't
just let like make makes many may me might mine more most much must my need needs needed no nor not now of off once one only other our ours out over own per please put same say shall she should so some something somebody someone
still such take takes than their them then there these they thing things those through too two under until up upon us use used using very want wants way we well were what's whether while whom whose without would yes yet you your yours
happen happens happened mean means tell say says know find work works anything anyone nothing long far often big first second new different kind able really actually exactly right don't doesn't can't""".split())
VAGUE=re.compile(r"\b(this|these|given|following|above|previous|next|same) (section|passage|passages|text|excerpt|paragraph|chapter|table|figure|page|piece|snippet|extract|listing|appendix|diagram)\b|\b(in|by|from|to|of|does|according to) the (passage|excerpt|paragraph|chapter|section|snippet|extract|text|document)\b|\bthe (passage|excerpt|snippet)\b|\bthe (table|figure|text|section|list|example) (above|below|here|says|shows|mentions|describes)\b|\b(mentioned|described|listed|shown|given|stated) (here|above|below)\b|\baccording to the (table|figure|manual|guide|article|paper|report)\b",re.I)
def content(t): return [stem(w) for w in plain_words(t) if w not in FUNC and w not in STOPWORDS and (len(w)>1 or w.isdigit())]
_TR=str.maketrans({'’':"'",'‘':"'",'“':'"','”':'"','–':'-','—':'-','‐':'-','‑':'-','−':'-','\u00a0':' ','…':'...','ﬁ':'fi','ﬂ':'fl'})
def loose(t): return re.sub(r'\s+',' ',norm(t.translate(_TR)).replace('|',' ')).strip()
def place(a,text):
    """The exact words of the passage for an answer that differs only in quotes, dashes, cell bars, spaces or capitals; '' when it does not stand there."""
    a=a.strip().strip('|').strip()
    if not a: return ''
    if norm(a) in norm(text): return a
    want=re.findall(r'[^\s|]+',a.translate(_TR).lower())
    toks=[(m.group(0).translate(_TR).lower(),m.start(),m.end()) for m in re.finditer(r'[^\s|]+',text)]
    w=[x for x,_,_ in toks]
    for k in range(len(w)-len(want)+1):
        if w[k:k+len(want)]==want: return text[toks[k][1]:toks[k+len(want)-1][2]]
    core=[x.strip('.,;:()[]"\'') for x in want]; cw=[x.strip('.,;:()[]"\'') for x in w]
    for k in range(len(w)-len(want)+1):
        if cw[k:k+len(core)]==core: return text[toks[k][1]:toks[k+len(core)-1][2]]
    return ''
def full(p): return (p['head']+'\n' if p['head'] else '')+p['text']
STYLES=('everyday','expert','keywords','two-part')
def check(d,ps,allowed,strict=True):
    """(clean record, '') or (None, reason). allowed: the passage numbers the writer has seen."""
    q=d.get('q'); st=d.get('style'); a=d.get('a'); p=d.get('p')
    if p is None and not a and isinstance(d.get('near'),list): p=[]
    if not isinstance(q,str) or not isinstance(st,str) or not isinstance(p,list) or not isinstance(a,(str,type(None))): return None,'a field is missing or of the wrong kind'
    q=re.sub(r'\s+',' ',q).strip(); a=(a or '').strip(); st=st.strip().lower().replace('two part','two-part').replace('keyword','keywords').replace('keywordss','keywords')
    if st not in STYLES: return None,'unknown style'
    try: p=[int(re.sub(r'\D','',str(x))) for x in p]
    except ValueError: return None,'a passage number is no number'
    if len(q.split())<(2 if st=='keywords' else 3): return None,'too short'
    if len(q.split())>45: return None,'too long'
    if st=='keywords' and (len(q.split())>9 or q.endswith('?') or re.match(r'(how|why|what|which|who|when|where|do|does|did|is|are|can|may|must|should|will)\b',q,re.I) and len(q.split())>5): return None,'key words that are a sentence'
    if VAGUE.search(q): return None,'says "this section", "the text", ...'
    p=list(dict.fromkeys(p))
    if not p and not a:
        near=[]
        for x in d.get('near') or []:
            try: x=int(re.sub(r'\D','',str(x)))
            except ValueError: continue
            if x in allowed: near.append(x)
        return dict(q=q,style=st,p=[],a='',near=list(dict.fromkeys(near)),look=re.sub(r'\s+',' ',' '.join(d['look']) if isinstance(d.get('look'),list) else str(d.get('look') or ''))[:120],answerable=False),''
    if not p: return None,'an answer without a passage'
    if any(x not in allowed for x in p): return None,'a passage that does not exist in the piece'
    if len(p)>6: return None,'more than six passages'
    if not a: return None,'no answer words'
    if len(a.split())>25: return None,'answer longer than 25 words'
    hit=[(x,place(a,full(ps[x]))) for x in p]; hit=[(x,y) for x,y in hit if y]
    if not hit: return None,'the answer words do not stand in the passages'
    a=hit[0][1]
    if len(a.split())>25: return None,'answer longer than 25 words'
    if not re.search(r'\w',a): return None,'no answer words'
    r=dict(q=q,style=st,p=p,a=a,answerable=True); a2=d.get('a2')
    if isinstance(a2,str) and a2.strip():
        h2=[y for y in (place(a2,full(ps[x])) for x in p) if y]
        if h2 and len(h2[0].split())<=25: r['a2']=h2[0]
        elif st=='two-part': return None,'the second answer does not stand in the passages'
    text='\n'.join(full(ps[x]) for x in p); have=set(content(text)); c=content(q)
    share=sum(w in have for w in c)/max(1,len(c)); r['share']=round(share,2)
    if len(set(c))<(1 if st=='everyday' else 2): return None,'no words that say what it is about'
    if st=='everyday' and share>0.5: return None,'everyday question with more than half of its words out of the passage'
    if st!='keywords':
        w=plain_words(q); t=' '+' '.join(plain_words(text))+' '
        if any(' '+' '.join(w[k:k+7])+' ' in t for k in range(max(1,len(w)-6)) if len(w[k:k+7])==min(7,len(w)) and len(w)>=5): return None,'copy of the passage'
    return r,''
