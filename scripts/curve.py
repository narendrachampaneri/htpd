"""Compare networks on the same proof sets.  curve.py NET... : for several limits, repaired characters (pictures) and damage"""
import sys,collections,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of,alike
R=load('proof.pkl'); F=load('fonts-proof.pkl'); A=[]
for name,g,_ in R:
    groups=collections.defaultdict(list)
    for q in g:
        if q[5] is not None: groups[q[1],q[2]].append(q)
    A+=[(name,q,len(v)) for v in groups.values() for q in v]
XA=np.array([q[5] for _,q,_ in A],np.float32)/255; XF=np.array([x for _,x,_ in F],np.float32)/255
def table(net):
    PA,PF=net.predict(XA),net.predict(XF); isS=np.array([c in SIGNS for c in net.classes]); rows=[]
    def low(P,c):   # probability of the claimed character with those that look like it
        k=[net.index[x] for x in alike(c) if x in net.index]; return P[k].sum()
    ev=[]   # (p sign, p claim, kind, characters, small font)
    for (name,q,_),p in zip(A,PA):
        i=int(p.argmax()); s=net.classes[i]; v=verified(q[7]); small=q[3]<20
        if v is None: continue
        v=same(v); b=bad(q[2]); c=None if b else same(chr(q[2])); wrong=b or c!=v and v not in alike(c)
        if not isS[i] or not b and (c not in net.index or s in alike(c)):
            if wrong and v in SIGNS and small: ev.append((0,1,'missed',q[4],small))
            continue
        ok=s==v or v in alike(s); ev.append((float(p[i]),0. if b else float(low(p,c)),'repaired' if ok and wrong else 'missed' if wrong and v in SIGNS and not ok else 'damaged' if not wrong else 'wrong',q[4],small))
    fe=[]
    for (ch,x,s),p in zip(F,PF):
        i=int(p.argmax()); c=same(ch); t=net.classes[i]
        if isS[i] and c in net.index and t not in alike(c): fe.append((float(p[i]),float(low(p,c)),ch))
        if isS[i] and not (t==c or c in alike(t)) and ch not in 'ГПФдфттΩ': rows.append((float(p[i]),f'{ch}→{t}'))
    return ev,fe,rows
if __name__=='__main__':
    for f in sys.argv[1:]:
        net=net_of(f); ev,fe,lost=table(net); print(f, 'weights',sum(a.size for a in net.W), 'signs to repair in small fonts:',sum(e[3] for e in ev if e[2] in('repaired','missed') and e[4]))
        for T1 in (.5,.6,.7,.8,.9,.95):
            o=[]
            for T2 in (.02,.005):
                s=[e for e in ev if e[0]>=T1 and e[1]<=T2]; k=lambda n,small=True: [e for e in s if e[2]==n and (e[4] or not small)]
                o.append(f"T2 {T2}: repaired {sum(e[3] for e in k('repaired'))} ({len(k('repaired'))}) damaged {sum(e[3] for e in k('damaged'))} ({len(k('damaged'))}), in large fonts {len(k('damaged',False))-len(k('damaged'))}, wrong {len(k('wrong'))}, new fonts {sum(e[0]>=T1 and e[1]<=T2 for e in fe)}")
            print(f'   T1 {T1}:',' | '.join(o),'| lost code, wrong sign in new fonts',sum(r[0]>=T1 for r in lost))
