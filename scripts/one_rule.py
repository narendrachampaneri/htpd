"""One rule for both: a font with 20 or more characters on a page, or with one character that is drawn as a letter or digit (as claimed, or without a claim), is a font of text: nothing in it is changed.
one_rule.py NET T_claim T_lost [data...]"""
import sys,collections,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of,alike
def run(net,T1,T0,files,T2=.02,show=True):
    clear={c for c in net.index if c.isascii() and c.isalnum() and not any(k in SIGNS for k in alike(c))}; c=collections.Counter(); lines=collections.defaultdict(collections.Counter); docs=collections.defaultdict(set)
    for data in files:
        for name,g,_ in load(data):
            fonts=collections.defaultdict(list)
            for q in g:
                if q[5] is None or 0xD800<=q[2]<0xE000 or q[2]==2 and (not q[7] or any(x in '-‐­' for x in q[7])): continue
                fonts[q[1]].append(q)
            for f,qs in fonts.items():
                big=max(q[3] for q in qs)>=20
                if big and not any(bad(q[2]) for q in qs): continue
                P=net.predict(np.array([q[5] for q in qs],np.float32)/255); text=big; textlost=False
                def claim(q,p): a=same(chr(q[2])); return float(sum(p[net.index[k]] for k in alike(a) if k in net.index)) if a in net.index else 1.
                for q,p in zip(qs,P):
                    if bad(q[2]): text|=net.classes[int(p.argmax())] in clear and p.max()>.5
                    else: text|=same(chr(q[2])) in clear and claim(q,p)>.5
                for q,p in zip(qs,P):
                    b=bad(q[2]); i=int(p.argmax()); s=net.classes[i]; v=verified(q[7]); v=same(v) if v else None; a=None if b else same(chr(q[2])); k='lost' if b else 'claim'
                    wrong=v in SIGNS and (b or a!=v and v not in alike(a)) if v else False
                    would=s in SIGNS and p[i]>=(T0 if b else T1) and (b or a in net.index and s not in alike(a) and claim(q,p)<=T2)
                    if wrong: c[k,'to repair']+=q[4]
                    if would and text and (v is None or wrong): c[k,'held back by the font rule'+(' (checked)' if wrong else '')]+=q[4]; lines['held '+k][f'{s} ({v}) {name} {f[-12:]}{" big" if big else ""}']+=q[4]
                    if would and not text:
                        ok=v is not None and (s==v or v in alike(s)); r='right' if ok and wrong else 'DAMAGED' if v and not wrong and not ok and not b else 'wrong' if v and not ok else 'unchecked'
                        c[k,r]+=q[4]; docs[k,r].add(name)
                        if r in('DAMAGED','wrong'): lines[r][f'{chr(q[2]) if not b else "%X"%q[2]}→{s} ({v}) {name} {f[-12:]} {p[i]:.2f}']+=q[4]
    print(T1,T0,{' '.join(k):n for k,n in sorted(c.items())},{' '.join(k):len(v) for k,v in docs.items()})
    if show: print(*[f'  {k}: {v.most_common(22)}' for k,v in lines.items()],sep='\n')
if __name__=='__main__': run(net_of(sys.argv[1]),float(sys.argv[2]),float(sys.argv[3]),sys.argv[4:] or ['proof.pkl'])
