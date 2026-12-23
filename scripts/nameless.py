import sys,collections; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *
c=collections.Counter(); arts=collections.defaultdict(set); names=collections.Counter()
for d in ('learn.pkl','proof.pkl'):
    for name,g,_ in load(d):
        for q in g:
            k='nameless' if q[1] in('?','') else 'named'; b='lost' if bad(q[2]) else 'claim'; v=verified(q[7]); w=v and (bad(q[2]) or same(v)!=same(chr(q[2])))
            c[k,b,'picture' if q[5] is not None else q[6]]+=1; arts[k,b].add(name)
            if k=='nameless' and w: names[name,chr(q[2]) if not bad(q[2]) else '%X'%q[2],v]+=q[4]
print(c); print({k:len(v) for k,v in arts.items()}); print(names.most_common(30))
