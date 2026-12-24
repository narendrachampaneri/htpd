"""The whole way: candidates, judge, budget. On the 374 natural questions of the 12 manuals (never used for training here) and the 97 tuning questions."""
import time,torch; from common import *; import bert
def load(p):
    if p.endswith('.pt'): d=torch.load(p,weights_only=False); c=d['cfg']; m=bert.Bert(c['h'],c['layers'],c['a'],c['f'],c['vocab'],c['pos'],c['out']); m.load_state_dict(d['state']); return m.eval()
    return bert.load(p)
def sets():
    r=[]
    for name,fs in {'natural':sorted(glob.glob('/home/user/htpd/model/train_questions/*.jsonl')),'tuning':['/home/user/htpd/eval/questions/riscv-priv.jsonl','/home/user/htpd/eval/questions/aaelf64.jsonl']}.items():
        for f in fs:
            qs=[json.loads(l) for l in open(f) if l.strip()]; r.append((name,Doc(f"/home/user/htpd/eval/bundles/{qs[0]['bundle']}.htpd"),qs))
    return r
def measure(name,score,SETS,k=100,every=1,budgets=(300,700,1200)):
    R=collections.defaultdict(list); t=0; np_=0; best=[]
    for nm,D,qs in SETS:
        for q in qs[::every]:
            c=D.cand(q['question'],k); t0=time.time(); s=score(q['question'],[D.t[i] for i in c]) if score else [-j for j in range(len(c))]; t+=time.time()-t0; np_+=len(c); o=[c[j] for j in sorted(range(len(c)),key=lambda j:-s[j])]
            if q['kind']==4: R[nm+' none'].append(max(s)); continue
            an=[norm(x) for x in (q['answer'] if isinstance(q['answer'],list) else [q['answer']])]; R[nm+' max'].append(max(s) if s else -99); g=gold(q,D.ps,D.n)
            if all(g): R[nm+' rank'].append(min([o.index(i)+1 for i in g[0] if i in o] or [999]))
            for b in budgets:
                got=[]; n=0
                for i in o:
                    z=count_tokens(D.ps[i]['text'])+8
                    if got and n+z>b: break
                    got.append(i); n+=z
                e=' '.join(D.n[i] for i in sorted(got)); R[f'{nm} text {b}'].append(all(x in e for x in an)); R[f'{nm} size {b}'].append(n)
    m=lambda x:sum(x)/max(1,len(x))
    for nm in ('natural','tuning'):
        r=R[nm+' rank']; print(f'{name[-28:]:28} {nm:8} first {m([x==1 for x in r]):.3f} in 3 {m([x<=3 for x in r]):.3f} in 5 {m([x<=5 for x in r]):.3f} in 10 {m([x<=10 for x in r]):.3f} candidates {m([x<999 for x in r]):.3f} | answer in the text '+'  '.join(f'{b}: {m(R[f"{nm} text {b}"]):.3f}' for b in budgets),flush=True)
    print(f'   {1000*t/max(1,np_):.2f} ms per candidate, {np_} candidates'); return R
if __name__=='__main__':
    torch.set_num_threads(int(sys.argv[1])); ST=sets(); T=bert.tok('m/ce-l2h128'); every=int(sys.argv[2])
    for p in sys.argv[3:]:
        if p=='words': measure(p,None,ST,every=every)
        elif p=='gte': from teach import Teacher; G=Teacher('m/gte'); measure(p,lambda q,c:G.score([(q,x) for x in c]),ST,every=every)
        else: M=load(p); measure(p,lambda q,c:bert.score(M,T,[(q,x) for x in c]),ST,every=every)
