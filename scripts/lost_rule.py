"""Lost codes: what does the rule 'no other character of the font reads as a letter or digit' cost and bring?  lost_rule.py NET T"""
import sys,collections,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of,alike
net=net_of(sys.argv[1]); T=float(sys.argv[2]); clear={c for c in net.index if c.isascii() and c.isalnum() and not any(k in SIGNS for k in alike(c))}; LET=[net.index[c] for c in clear]
c=collections.Counter(); blocked=collections.Counter(); wrong=collections.Counter(); free=collections.Counter()
for data in ('proof.pkl','learn.pkl'):
    for name,g,_ in load(data):
        fonts=collections.defaultdict(list)
        for q in g:
            if q[5] is not None and bad(q[2]) and not 0xDC00<=q[2]<0xE000 and not 0xD800<=q[2]<0xDC00 and not(q[2]==2 and (not q[7] or any(x in '-‐­' for x in q[7]))): fonts[q[1]].append(q)
        for f,qs in fonts.items():
            P=net.predict(np.array([q[5] for q in qs],np.float32)/255); top=P.argmax(1); letters=[net.classes[i] for p,i in zip(P,top) if i in LET and p[i]>.5]
            for q,p,i in zip(qs,P,top):
                s=net.classes[i]; v=verified(q[7]); 
                if s not in SIGNS or p[i]<T: 
                    if v and same(v) in SIGNS: c['missed']+=q[4]
                    continue
                k='blocked' if letters else 'free'; c[k]+=q[4]; c[k+' pictures']+=1
                if v:
                    ok=s==same(v) or same(v) in alike(s); c[k+(' right' if ok else ' wrong')]+=q[4]
                    if not ok: wrong[f'{k} {s} (is {v}) {name} {f[-14:]} {q[2]:X} {p[i]:.2f}']+=q[4]
                    elif letters: blocked[f'{s} {name} {f[-14:]} {"".join(letters)[:12]}']+=q[4]
                elif letters: blocked[f'? {s} {name} {f[-14:]} {"".join(letters)[:12]}']+=q[4]
print(sys.argv[1],T,dict(c)); print('blocked:',blocked.most_common(40)); print('wrong:',wrong.most_common(30))
