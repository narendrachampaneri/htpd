"""The complete rules on the proof articles.  rules.py NET...
claims: a sign is written when p>=T1, the claim has at most T2, and the font is no text font (no other letter agrees, fewer than 20 characters)
lost codes: a sign is written when p>=T1"""
import sys,collections,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of,alike
def cases(net,R):
    clear={c for c in net.index if c.isascii() and c.isalnum() and not any(k in SIGNS for k in alike(c))}; out=[]
    for name,g,_ in R:
        big=collections.Counter(); g=[q for q in g if q[5] is not None]
        for q in g: big[q[1]]=max(big[q[1]],q[3])
        use=[q for q in g if bad(q[2]) or big[q[1]]<20]
        if not use: continue
        P=net.predict(np.array([q[5] for q in use],np.float32)/255); text=set()
        def claim(q,p):
            c=same(chr(q[2])); return float(sum(p[net.index[k]] for k in alike(c) if k in net.index)) if c in net.index else 1.
        for q,p in zip(use,P):
            if not bad(q[2]) and same(chr(q[2])) in clear and claim(q,p)>.5: text.add(q[1])
        for q,p in zip(use,P):
            i=int(p.argmax()); s=net.classes[i]; v=verified(q[7]); v=same(v) if v else None; b=bad(q[2]); c=None if b else same(chr(q[2]))
            wrong=v is not None and (b or c!=v and v not in alike(c))
            ok=v is not None and (s==v or v in alike(s))
            allowed=s in SIGNS and (b or c in net.index and s not in alike(c) and q[1] not in text)
            out.append((name,q,s,float(p[i]),0. if b else claim(q,p),b,allowed,wrong,ok,v))
    return out
if __name__=='__main__':
    show='list' in sys.argv; R=load('proof.pkl')
    for f in [a for a in sys.argv[1:] if a.endswith('.npz')]:
        C=cases(net_of(f),R); print(f)
        for b,label in ((False,'claims'),(True,'lost codes')):
            w=[x for x in C if x[5]==b and x[7] and x[9] in SIGNS]; print('  ',label,': wrong signs in all',sum(x[1][4] for x in w),'characters',len(w),'pictures,',len({x[0] for x in w}),'articles')
            for T1 in (.5,.6,.7,.8,.9):
                o=[]
                for T2 in ((.05,.02,.005) if not b else (1,)):
                    y=[x for x in C if x[5]==b and x[6] and x[3]>=T1 and x[4]<=T2]; r=[x for x in y if x[7] and x[8]]; d=[x for x in y if x[9] is not None and not x[7]]; z=[x for x in y if x[7] and not x[8]]; u=[x for x in y if x[9] is None]
                    o.append(f"{'T2 '+str(T2)+': ' if not b else ''}repaired {sum(x[1][4] for x in r)} ({len(r)}) damaged {sum(x[1][4] for x in d)} ({len(d)}) wrong {sum(x[1][4] for x in z)} ({len(z)}) unchecked {sum(x[1][4] for x in u)} ({len(u)})")
                print('      T1',T1,'|',' | '.join(o))
            if show:
                T1,T2=(.6,.02); y=[x for x in C if x[5]==b and x[6] and x[3]>=T1 and x[4]<=T2 and not(x[7] and x[8])]
                print('      changed at .6/.02, not confirmed:',collections.Counter({(f"{x[1][2]:X}" if b else chr(x[1][2]))+'→'+x[2]+(f' (is {x[9]})' if x[9] else '')+f' {x[0][:11]} {x[1][1][-10:]} {x[3]:.2f}':x[1][4] for x in y}).most_common(70))
                m=[x for x in w if not(x[6] and x[3]>=T1 and x[4]<=T2)]; print('      missed at .6/.02:',collections.Counter({f"{x[1][2]:X}→({x[9]}) {x[0][:11]} {x[1][1][-10:]} read as {x[2]} {x[3]:.2f}{'' if x[6] else ' not allowed'}":x[1][4] for x in m}).most_common(40))
