"""Does a small network find the right passage better? Natural questions (training documents) and the tuning questions."""
import sys, json, glob, time, math, collections, pickle, torch
from passages import *
import bert
sys.path.insert(0,'/home/user/htpd/reader')
from htpd_reader.tokens import plain_words, STOPWORDS
from htpd_reader.retriever import stem
torch.set_num_threads(2); name=sys.argv[1]; top=int(sys.argv[2]); limit=int(sys.argv[3]) if len(sys.argv)>3 else 10**9
from bm import *
if __name__=='__main__':
    sets={'natural':[p for p in glob.glob('/home/user/htpd/model/train_questions/*.jsonl')],'tuning':['/home/user/htpd/eval/questions/riscv-priv.jsonl','/home/user/htpd/eval/questions/aaelf64.jsonl']}
    M=bert.load('m/'+name) if name!='none' else None; T=bert.tok('m/tiny4'); res=collections.defaultdict(list); npairs=0; t0=time.time(); store=[]
    for sname,files in sets.items():
        for f in sorted(files):
            qs=[json.loads(l) for l in open(f) if l.strip()]; qs=[q for q in qs if q['kind']!=4][:limit]; ps=passages(open_bundle(f"/home/user/htpd/eval/bundles/{qs[0]['bundle']}.htpd")); texts=[norm((p['head']+'\n' if p['head'] else '')+p['text']) for p in ps]
            bm=BM([toks(p['text'])+toks(p['head'])+toks(p['path'].split(' > ')[-1]) for p in ps])
            for q in qs:
                g=gold(q,ps,texts)
                if not all(g): res[sname+' no gold'].append(1); continue
                r=bm.rank(toks(q['question'])); cand=[i for i,_ in r[:top]]; bs=dict(r)
                rb=min([cand.index(i)+1 for h in g[:1] for i in h if i in cand] or [999]); res[sname+' bm25'].append(rb)
                if M is not None and cand:
                    pairs=[(q['question'],(ps[i]['path'].split(' > ')[-1]+'. '+(ps[i]['head']+' ' if ps[i]['head'] else '')+ps[i]['text'])) for i in cand]; s=bert.score(M,T,pairs); npairs+=len(pairs); store.append((sname,q,cand,s,[bs[i] for i in cand],[sorted(h) for h in g]))
                    o=sorted(range(len(cand)),key=lambda j:-s[j]); rn=min([o.index(cand.index(i))+1 for i in g[0] if i in cand] or [999]); res[sname+' '+name].append(rn)
                    mx=max(bs[i] for i in cand); o=sorted(range(len(cand)),key=lambda j:-(s[j]+6*bs[cand[j]]/mx)); res[sname+' '+name+'+bm25'].append(min([o.index(cand.index(i))+1 for i in g[0] if i in cand] or [999]))
    for k,v in res.items():
        if 'no gold' in k: print(k,len(v)); continue
        print(f'{k:26} n {len(v):4}  first {sum(x==1 for x in v)/len(v):.3f}  first 3 {sum(x<=3 for x in v)/len(v):.3f}  first 5 {sum(x<=5 for x in v)/len(v):.3f}  first 10 {sum(x<=10 for x in v)/len(v):.3f}  first 20 {sum(x<=20 for x in v)/len(v):.3f}  in candidates {sum(x<999 for x in v)/len(v):.3f}')
    print('pairs',npairs,'seconds',round(time.time()-t0,1)); pickle.dump(store,open(f'store-{name}.pkl','wb'))
