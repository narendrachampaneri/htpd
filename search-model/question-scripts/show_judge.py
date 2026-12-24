import sys; from common import *
part=sys.argv[1]; mode=sys.argv[2]; lim=int(sys.argv[3]); assert part!='blind'
c={}
for l in open(W/f'{part}_checked.jsonl',encoding='utf-8'): d=json.loads(l); c[(d['doc'],d['q'])]=d
st=collections.Counter(); ex=[]
for l in open(W/f'{part}_judged.jsonl',encoding='utf-8'):
    j=json.loads(l)
    for v in j['v']:
        d=c.get((j['doc'],v['q']))
        if not d: continue
        fl=set(v['full']); p=set(d['p'])
        if d['answerable']:
            k='same' if fl==p else 'writer not found' if not p&fl else 'more passages' if fl>p else 'fewer or others'
            if k=='writer not found': k+=(' (part)' if p&set(v['part']) else ' (nothing)')
        else: k='unanswerable: stays' if not fl else 'unanswerable: answered'
        st[(d['style'] if d['answerable'] else '-',k)]+=1; ex.append((k,d,v))
print(collections.Counter(k for k,_,_ in ex)); print(sorted(st.items()))
rng=random.Random(5); rng.shuffle(ex); n=0
for k,d,v in ex:
    if mode in k:
        ps=passages_of(d['doc']); print('--',k,d['doc'],d['style'],'|',d['q'],'| a:',d['a'],'| a2:',d.get('a2'),'| p',d['p'],'full',v['full'],'part',v['part'])
        for x in list(dict.fromkeys(d['p']+v['full']))[:5]: print('     ',x,('*' if x in d['p'] else ' '),passages_of(d['doc'])[x]['path'].split(' > ')[-1][:50],'|',full(ps[x])[:330].replace('\n',' // '))
        n+=1
        if n>=lim: break
