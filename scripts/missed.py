"""Which signs are still missed, and why.  missed.py NET DATA..."""
import sys,collections,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of,alike
net=net_of(sys.argv[1]); clear={c for c in net.index if c.isascii() and c.isalnum() and not any(k in SIGNS for k in alike(c))}
miss=collections.Counter(); ex=collections.defaultdict(list); tot=collections.Counter()
for data in sys.argv[2:]:
    for name,g,_ in load(data):
        fonts=collections.defaultdict(list)
        for q in g:
            if q[5] is None or 0xD800<=q[2]<0xE000 or q[2]==2 and (not q[7] or any(x in '-‐­' for x in q[7])): continue
            fonts[q[1]].append(q)
        for f,qs in fonts.items():
            big=max(q[3] for q in qs)>=20
            if big and not any(bad(q[2]) for q in qs): continue
            need=[q for q in qs if (v:=verified(q[7])) and (same(v) in SIGNS or same(v)=='v' and v=='ν') and (bad(q[2]) or same(chr(q[2]))!=same(v))]
            if not need: continue
            P=net.predict(np.array([q[5] for q in qs],np.float32)/255); text=big
            def claim(q,p): a=same(chr(q[2])); return float(sum(p[net.index[k]] for k in alike(a) if k in net.index)) if a in net.index else 1.
            for q,p in zip(qs,P):
                if bad(q[2]): text|=net.classes[int(p.argmax())] in clear and p.max()>.5
                else: text|=same(chr(q[2])) in clear and claim(q,p)>.5
            for q,p in zip(qs,P):
                if not any(q is n for n in need): continue
                v=verified(q[7]); b=bad(q[2]); i=int(p.argmax()); s=net.classes[i]; tot['need']+=1; a='lost' if b else chr(q[2])
                done=not text and s in SIGNS and p[i]>=(.6 if b else .8) and (b or same(a) in net.index and s not in alike(same(a)) and claim(q,p)<=.02)
                if done: tot['done']+=1; continue
                k=(a,v,'font of text' if text else 'claim not known' if not b and same(a) not in net.index else 'alike' if not b and same(v) in alike(same(a)) else 'claim possible' if not b and claim(q,p)>.02 else 'not sure' if s in SIGNS else 'other best')
                miss[k]+=q[4]; ex[k].append(f'{name}:{f[-10:]} '+' '.join(f'{net.classes[j] or "other"}{p[j]:.2f}' for j in p.argsort()[::-1][:3])+(f' claim {claim(q,p):.3f}' if not b else ''))
print(dict(tot))
for k,n in miss.most_common(60): print(n,*k,'|',' ; '.join(ex[k][:3]))
