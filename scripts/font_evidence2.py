"""Rule: a claim stands when another letter or digit of the same font in the document is drawn as claimed (letters that look like a sign do not count), or when the font has 20 or more characters on a page."""
import sys,collections; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of,alike
net=net_of(sys.argv[1]); clear={c for c in net.index if c.isascii() and c.isalnum() and not any(k in SIGNS for k in alike(c))}
print('letters and digits that count:',''.join(sorted(clear)))
tot=collections.Counter(); lines=[]; lost=collections.Counter(); lostdocs=collections.defaultdict(set)
for data in ('proof.pkl','learn.pkl'):
    for name,g,_ in load(data):
        fonts=collections.defaultdict(list)
        for q in g:
            if q[5] is not None: fonts[q[1]].append(q)
            if bad(q[2]) and q[2]!=2:
                v=verified(q[7]); k='empty' if q[5] is None else 'no publisher character' if v is None else 'sign' if same(v) in SIGNS else 'dash' if same(v) in '−-—' else 'letter or digit' if v.isalnum() else 'other'
                lost[k,'small font' if q[3]<20 else 'large font']+=q[4]; lostdocs[k].add(name)
        for f,qs in fonts.items():
            big=max(q[3] for q in qs)>=20; qs=[q for q in qs if not bad(q[2])]
            isw=lambda q: verified(q[7]) and same(verified(q[7])) in SIGNS and same(chr(q[2])) in net.index and same(verified(q[7])) not in alike(same(chr(q[2])))
            wrong={chr(q[2]) for q in qs if isw(q)}
            if not wrong: continue
            P=net.predict(np.array([q[5] for q in qs],np.float32)/255); agree=collections.Counter()
            for q,p in zip(qs,P):
                c=same(chr(q[2]))
                if c in clear and chr(q[2]) not in wrong and sum(p[net.index[k]] for k in alike(c) if k in net.index)>.5: agree[c]+=1
            kind='letter or digit' if any(c.isascii() and c.isalnum() for c in wrong) else 'other claim'
            tot[kind,'fonts']+=1; tot[kind,'20 or more characters']+=big; tot[kind,'another letter agrees']+=bool(agree) and not big
            if big or agree: lines.append((name,f[-18:],''.join(sorted(wrong)),[f"{chr(q[2])}→{verified(q[7])} x{sum(q[7].values())}" for q in qs if isw(q)][:3],'big' if big else '','agree:'+''.join(sorted(agree))[:30]))
print(dict(tot)); print(*lines[:60],sep='\n'); print('lost codes (characters):',dict(lost)); print({k:len(v) for k,v in lostdocs.items()})
