"""The whole writing in one run that needs nobody: first BLIND, then TRAIN in rounds over all documents. At most 5 runs of claude at a time.
Can be started again at any time: nothing is done or paid twice. Stops at the budget. When claude answers with a usage limit, everybody waits 10 minutes and tries again, at most 30 times.
After every finished piece its questions are appended to qa/train.jsonl or qa/blind.jsonl in their last form. Prints counts only."""
import sys, concurrent.futures as cf; from common import *; import judge as J, make_train as MT, make_blind as MB, final as F
WORKERS=5; STOP_AT=float(sys.argv[1]) if len(sys.argv)>1 else 8.9; WANT=int(sys.argv[2]) if len(sys.argv)>2 else 7000; BLIND_MOST=4.6
D=docs(); cpu=threading.Lock(); out=threading.Lock(); halt=threading.Event(); gate=dict(until=0.0,n=0); T0=time.time()
def say(*a): print(time.strftime('%H:%M:%S',time.gmtime()),*a,flush=True)
LIMIT=re.compile(r'\b429\b|hit your .{0,20}limit|usage limit|limit reached|out of .{0,12}usage',re.I); BUSY=re.compile(r'overloaded|\b5\d\d\b|timeout|Timeout|JSONDecode|Expecting value',re.I)
def call(prompt,model,what):
    bad=0
    while True:
        while time.time()<gate['until'] and not halt.is_set(): time.sleep(5)
        if halt.is_set() or (Q/'STOP').exists(): raise Budget('stopped')
        try: t,c,e=ask(prompt,model,what,reserve=BUDGET-STOP_AT)
        except Budget as b: halt.set(); say('budget reached:',b); raise
        if e and LIMIT.search(e):
            with out:
                if time.time()>=gate['until']:
                    gate['n']+=1
                    if gate['n']>30: halt.set(); say('30 waits are over, stop')
                    else: gate['until']=time.time()+600; say('usage limit, wait 10 minutes, number',gate['n'],'|',e[:90])
            continue
        if e and e!='refusal' and bad<3 and BUSY.search(e): bad+=1; time.sleep(20*bad); continue
        return t,c,e
class Part:
    def __init__(s,name,M):
        s.name=name; s.M=M; s.raw={}; s.judged={}; s.done=set(); s.seen=set(); s.sets=collections.defaultdict(list); s.count=collections.Counter(); s.per=collections.defaultdict(collections.Counter); s.why=collections.Counter()
        s.fraw=W/f'{name}_raw.jsonl'; s.fj=W/f'{name}_judged.jsonl'; s.fd=W/f'{name}_done.jsonl'; s.fout=Q/f'{name}.jsonl'
        for f,h in ((s.fraw,s.raw),(s.fj,s.judged)):
            if f.exists():
                for l in open(f,encoding='utf-8'):
                    try: d=json.loads(l)
                    except ValueError: continue
                    if not d['err'] or d['err']=='refusal': h[d.get('key') or f"{d['doc']}/{d['k']}"]=d
        if s.fd.exists(): s.done={json.loads(l)['key'] for l in open(s.fd,encoding='utf-8')}
        if s.fout.exists():
            for l in open(s.fout,encoding='utf-8'): s.note(json.loads(l))
    def note(s,r):
        s.seen.add(' '.join(plain_words(r['q']))); s.sets[r['doc']].append(frozenset(content(r['q']))); s.count['a' if r['answerable'] else 'u']+=1; s.per[r['doc']]['a' if r['answerable'] else 'u']+=1
    def piece(s,i,k,ids):
        key=f'{i}/{k}'
        if key in s.done: return
        r=s.raw.get(key)
        if r is None:
            with cpu: pr=s.M.prompt(i,ids,s.M.SEED,D,k) if s.name=='blind' else s.M.prompt(i,ids,s.M.SEED,D)
            t,c,e=call(pr,s.M.MODEL,s.name); r=dict(doc=i,k=k,ids=ids,text=t,cost=c,err=e)
            with lock, open(s.fraw,'a',encoding='utf-8') as g: g.write(json.dumps(r,ensure_ascii=False)+'\n')
            s.raw[key]=r
        if r['err']: s.finish(key,[],collections.Counter({'pieces the writer refused or failed':1}),r['err']=='refusal'); return
        with cpu:
            ps=passages_of(i); why=collections.Counter(); cs=[]; lines,bad=json_lines(r['text']); why['no valid JSON']+=bad; why['lines']+=len(lines)+bad
            for d in lines:
                c,x=check(d,ps,set(r['ids']))
                if c: c['doc']=i; cs.append(c)
                else: why[x]+=1
        v={}
        if cs:
            j=s.judged.get(key)
            if j is None:
                order=list(cs); random.Random(key).shuffle(order)
                with cpu: pr,sh=J.build(i,order,D)
                t,c,e=call(pr,J.MODEL,s.name+' second reader'); x={}
                for d in json_lines(t)[0]:
                    try: m=int(d.get('n'))-1
                    except (TypeError,ValueError): continue
                    if 0<=m<len(order):
                        nums=lambda y:[int(z) for z in (y if isinstance(y,list) else []) if str(z).strip().isdigit() and int(z) in sh]
                        x[m]=dict(full=nums(d.get('full')),part=nums(d.get('part')))
                if not e and len(x)<len(order)*0.7: e='too few lines'
                j=dict(key=key,doc=i,cost=c,err=e,shown=len(sh),v=[dict(q=order[m]['q'],**y) for m,y in sorted(x.items())])
                with lock, open(s.fj,'a',encoding='utf-8') as g: g.write(json.dumps(j,ensure_ascii=False)+'\n')
            v={x['q']:x for x in j['v']}
        rs=[]
        with cpu:
            for c in cs:
                n,x=F.decide(c,v.get(c['q']),ps)
                if n: rs.append(n)
                else: why[x]+=1
        s.finish(key,rs,why,True)
    def finish(s,key,rs,why,ok):
        with out:
            keep=[]
            for r in rs:
                t=' '.join(plain_words(r['q'])); z=frozenset(content(r['q']))
                if t in s.seen or any(len(z&o)/max(1,len(z|o))>=0.8 for o in s.sets[r['doc']]): why['duplicate']+=1; continue
                s.note(r); keep.append(r)
            with open(s.fout,'a',encoding='utf-8') as g: g.write(''.join(json.dumps(r,ensure_ascii=False)+'\n' for r in keep)); g.flush(); os.fsync(g.fileno())
            if ok:
                s.done.add(key)
                with open(s.fd,'a',encoding='utf-8') as g: g.write(json.dumps(dict(key=key,kept=len(keep),why=why))+'\n')
            s.why.update(why); s.count['pieces']+=1
            if s.name=='train' and s.count['a']>=1500 and not (Q/'READY-1500').exists(): (Q/'READY-1500').write_text(f"{s.count['a']} answerable and {s.count['u']} not answerable questions stand in qa/train.jsonl; more are appended.\n"); say('READY-1500 written')
            if s.count['pieces']%25==0: s.report()
    def report(s): say(s.name,'pieces in this run',s.count['pieces'],'| answerable',s.count['a'],'not answerable',s.count['u'],'documents',len(s.per),'| spent',round(spent(),3),'| minutes',round((time.time()-T0)/60,1))
    def run(s,jobs,enough=lambda:False):
        todo=[(i,k,ids) for _,i,k,ids in jobs if f'{i}/{k}' not in s.done]; say(s.name,'pieces to do',len(todo))
        def one(x):
            if halt.is_set() or enough(): return
            try: s.piece(*x)
            except Budget: pass
            except Exception as e: say('error in a piece of',s.name,type(e).__name__,'' if s.name=='blind' else (x[0],x[1],str(e)[:120]))
        with cf.ThreadPoolExecutor(WORKERS) as ex: list(ex.map(one,todo))
        s.report()
def blind_spent(): return sum(json.loads(l)['cost'] for l in open(LEDGER,encoding='utf-8') if '"blind' in l)
def main():
    b=Part('blind',MB); (W/'blind_more.json').unlink(missing_ok=True); b.run(MB.jobs())
    for r in range(3):                                         # documents with too few questions get one more piece each time
        if halt.is_set(): break
        more=sorted(i for i in split()['blind'] if b.per[i]['a']<11 or b.per[i]['u']<2); have={i:max([int(k.split('/')[-1])-9 for k in b.done if k.startswith(i+'/') and int(k.split('/')[-1])>=10] or [0]) for i in more}
        if not more or b.count['a']+b.count['u']>=600 or blind_spent()+0.032*len(more)>BLIND_MOST: break
        say('blind: documents that get one more piece:',len(more)); json.dump({i:have[i]+1 for i in more},open(W/'blind_more.json','w')); b.run(MB.jobs())
    say('BLIND finished: answerable',b.count['a'],'not answerable',b.count['u'],'per document at least',min([b.per[i]['a'] for i in split()['blind']]),'dollars',round(blind_spent(),3))
    t=Part('train',MT); J1=MT.jobs(); written=[j for j in J1 if f'{j[1]}/{j[2]}' in t.raw]; rest=[j for j in J1 if f'{j[1]}/{j[2]}' not in t.raw]; had={j[1] for j in written}; first=[]
    for j in sorted(rest,key=lambda j:(j[2],j[0])):
        if j[1] not in had: had.add(j[1]); first.append(j)
    ks={(j[1],j[2]) for j in first}; random.Random('round1').shuffle(first); t.run(written+first+[j for j in rest if (j[1],j[2]) not in ks],lambda:t.count['a']>=WANT)
    say('TRAIN finished: answerable',t.count['a'],'not answerable',t.count['u']); (W/'DONE').write_text(json.dumps(dict(blind=b.count,train=t.count,spent=spent(),halted=halt.is_set(),waits=gate['n'])))
    say('all done, spent',round(spent(),3),'stopped early' if halt.is_set() else '')
if __name__=='__main__': main()
