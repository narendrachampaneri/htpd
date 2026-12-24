"""The teacher reads questions with candidate passages and gives scores. Works in small parts; run it again to go on."""
import time,torch; from common import *; from teach import Teacher
torch.set_num_threads(int(sys.argv[2])); src=sys.argv[1]; T=Teacher('m/gte'); os.makedirs('lab',exist_ok=True); limit=time.time()+float(sys.argv[3])*60
qs=[json.loads(l) for l in open(src) if l.strip()]; by=collections.defaultdict(list)
for i,q in enumerate(qs): by[q['doc']].append(q)
def key(q): return q['doc']+'|'+q['q']
import passages as P0
def oldp(d):
    c=N+'cache/'+d+'.htpd.pkl'
    if os.path.exists(c): return pickle.load(open(c,'rb'))['ps']
    return P0.passages(open_bundle(QA+f'docs/{d}.htpd'))
def find(D,o):   # the new passages that hold an old one
    t=norm(o['text']); return [i for i,p in enumerate(D.ps) if p['sec']==o['sec'] and (t[:80] in D.n[i] or (len(t)>=80 and D.n[i][:80] in t))][:2]
done=set()
for f in glob.glob('lab/*.jsonl'): done|={json.loads(l)['k'] for l in open(f)}
out=open(f'lab/{int(time.time())}.jsonl','a'); n=0; t0=time.time(); docs=sorted(by); random.Random(5).shuffle(docs)
for rnd in range(40):          # some questions of every document first
    for d in docs:
        todo=[q for q in by[d][rnd*4:rnd*4+4] if key(q) not in done]
        if not todo: continue
        if time.time()>limit: print('time is up',n,'questions',round(n/(time.time()-t0)*60),'per minute'); sys.exit()
        D=Doc(QA+f'docs/{d}.htpd'); pairs=[]; idx=[]; old=oldp(d)
        for q in todo:
            r=random.Random(key(q)); c=D.cand(q['q']); g=list(dict.fromkeys(j for p in q['p'] if p<len(old) for j in find(D,old[p]))); g+=[i for i in c if q['a'] and len(norm(q['a']))>12 and norm(q['a']) in D.n[i] and i not in g][:2]
            rest=[i for i in c if i not in g]; pick=rest[:7]+r.sample(rest[7:30],min(5,len(rest[7:30])))+r.sample(rest[30:],min(3,len(rest[30:])))+r.sample(range(len(D.ps)),min(1,len(D.ps))); pick=list(dict.fromkeys(g[:3]+pick)); idx.append((q,pick,len(g[:3]))); pairs+=[(q['q'],D.t[i]) for i in pick]
        s=T.score(pairs); a=0
        for q,pick,g in idx: out.write(json.dumps(dict(k=key(q),m=1,doc=q['doc'],q=q['q'],style=q.get('style'),ok=q.get('answerable',True),c=pick,g=g,s=[round(x,3) for x in s[a:a+len(pick)]]),ensure_ascii=False)+'\n'); a+=len(pick); n+=1
        out.flush()
print('all done',n)
