"""Judge a network on fonts it never saw: as if the PDF claimed the right character (damage?) and as if the code were lost (right sign?)"""
import sys,collections,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of,alike,decide
E=load('fonts-proof.pkl')
for f in sys.argv[3:]:
    net=net_of(f); T1,T2=float(sys.argv[1]),float(sys.argv[2]); P=net.predict(np.array([x for _,x,_ in E],np.float32)/255); c=collections.Counter(); dam=collections.Counter(); lost=collections.Counter(); w=collections.Counter()
    for (ch,x,s),p in zip(E,P):
        v=same(ch); b=net.classes[int(p.argmax())]
        if v in net.index: c['n']+=1; c['ok']+=b==v or v in alike(b)
        d=decide(net,('',s,ord(ch),1,1,x,'',{}),p,T1,T2)
        if d: dam[f'{ch}→{d}']+=1
        d=decide(net,('',s,1,1,1,x,'',{}),p,T1,T2)
        if v in SIGNS: lost['signs']+=1; lost['right']+=bool(d) and (d==v or v in alike(d)); lost['silent']+=not d
        if d and not (d==v or v in alike(d)): lost['WRONG']+=1; w[f'{ch}→{d}']+=1
    print(f'{f}: right {c["ok"]/c["n"]:.4f} of {c["n"]} | right claim, damaged {sum(dam.values())} of {len(E)}: {dam.most_common(14)} | lost code: {dict(lost)} {w.most_common(14)}')
