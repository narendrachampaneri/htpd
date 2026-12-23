"""Compare decision rules.  rules2.py NET DATA... ; prints right / wrong / damaged / unchecked and what is new compared to the rule of today"""
import sys,collections,numpy as np,pickle; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; import net_check; from net_check import net_of
net=net_of(sys.argv[1]); OLD=[set(g) for g in net_check.LOOK]
NEW=[set(g) for g in ("lI|1ıi![]","O0oQ°","-−—_~","'’‘′`´,","\"”“″","·•.","S5s","Zz2","Cc(","Vv","Ww","Xx×","Xχ","Uu","Kk","Kκ","Pp","tτ","/","<‹","⟨<","⟩>",">›","νυv","wω",":;","*","Yyγ","fﬁﬂﬀ","9g","6b","nη","Φφ","Θθ","∈ε","βB")]
KEYS=dict(zip('abgdezhqiklmnxoprstufcywGDQLXPSFYW','αβγδεζηθικλμνξοπρστυφχψωΓΔΘΛΞΠΣΦΨΩ'))
def al(c,L): return {c}|set().union(*[g for g in L if c in g])
def total(p,cs): return float(sum(p[net.index[k]] for k in cs if k in net.index))
def decide(q,p,look,group,keys):
    b=bad(q[2]); T=.6 if b else .8
    order=p.argsort()[::-1]; i=int(order[0]); s=net.classes[i]
    if group:
        i=next(int(j) for j in order if net.classes[j] in SIGNS); s=net.classes[i]
        sure=p[i]>=.3 and total(p,al(s,look)&(DASH if s in DASH else PRIME if s in PRIME else {s}))>=T
    else: sure=s in SIGNS and p[i]>=T
    if b: return s if sure else None
    a=same(chr(q[2]))
    if a not in net.index: return None
    cl=total(p,al(a,look))
    if keys and (g:=KEYS.get(chr(q[2]))) and same(g) in net.index and cl<=.02 and p[net.index[same(g)]]>=keys: return g
    return s if sure and s not in al(a,look) and cl<=.02 else None
DASH=set('-−—'); PRIME=set("′’'‘´`")
R=[r for d in sys.argv[2:] for r in load(d)]
base={}
for title,look,group,keys in ((('today',OLD,False,0),('keys .25',NEW,True,.25)) if len(sys.argv)<99 else ()):
    clear={c for c in net.index if c.isascii() and c.isalnum() and not any(k in SIGNS for k in al(c,look))}; res=collections.Counter(); new=collections.Counter(); n=0
    for name,g,_ in R:
        fonts=collections.defaultdict(list)
        for q in g:
            if q[5] is None or 0xD800<=q[2]<0xE000 or q[2]==2 and (not q[7] or any(x in '-‐­' for x in q[7])): continue
            fonts[q[1]].append(q)
        for f,qs in fonts.items():
            big=max(q[3] for q in qs)>=20
            if big: continue
            key=(name,f)
            if key not in base: base[key]=(net.predict(np.array([q[5] for q in qs],np.float32)/255),{})
            P,old=base[key]
            if any((net.classes[int(p.argmax())] in clear and p.max()>.5) if bad(q[2]) else (same(chr(q[2])) in clear and same(chr(q[2])) in net.index and total(p,al(same(chr(q[2])),look))>.5) for q,p in zip(qs,P)): continue
            for k,(q,p) in enumerate(zip(qs,P)):
                s=decide(q,p,look,group,keys)
                if title=='today': old[k]=s
                if s is None: continue
                v=verified(q[7]); v=same(v) if v else None; b=bad(q[2]); a=None if b else same(chr(q[2]))
                r='unchecked' if v is None else 'right' if same(s)==v or v in al(same(s),OLD) else 'DAMAGED' if a==v else 'wrong'
                res[('lost ' if b else 'claim ')+r]+=q[4]
                if s!=old.get(k): new[f"{'lost %X'%q[2] if b else chr(q[2])}→{s} is {v or '?'} {r}"]+=q[4]
    print(title,dict(res)); print('   new:',new.most_common(40))
