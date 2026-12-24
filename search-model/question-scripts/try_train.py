"""Test of the TRAIN prompt on a few pieces: prints what comes back and what the checks say."""
import sys, random; from common import *
import make_train as M
n=int(sys.argv[1]); seed=sys.argv[2]; tr=[i for i in split()['train']]; rng=random.Random(seed); D=docs()
pick=[rng.choice([i for i in tr if i[0]==k]) for k in ('a','w','c','a','w','a','w','c')[:n]]
import concurrent.futures as cf
def one(i):
    ids=pieces(i,how_many(i,sum(p['n'] for p in passages_of(i) if p['junk']!=1)),'try'+seed)[0]; pr=M.prompt(i,ids,'try'+seed,D); return i,ids,pr,ask(pr,'claude-haiku-5-5','try')
with cf.ThreadPoolExecutor(5) as ex: res=list(ex.map(one,pick))
for i,ids,pr,(t,c,e) in res:
    ps=passages_of(i); print('=====',i,D[i]['title'][:80],'| passages',len(ids),'tokens',sum(ps[j]['n'] for j in ids),'cost',round(c,5),e); g,bad=json_lines(t); print('lines',len(g),'bad json',bad)
    for d in g:
        r,why=check(d,ps,set(ids)); print(('ok ' if r else 'NO ')+str(d.get('style'))[:8].ljust(8),'|',d.get('q'),'|',d.get('p'),'|',d.get('a'),('| '+d['a2']) if d.get('a2') else '',f"| {r.get('share','')}" if r else '| '+why)
