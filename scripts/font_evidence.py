"""For fonts with a really wrong letter (publisher): do other letters of the same font agree with their pictures?"""
import sys,collections; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of,alike
net=net_of(sys.argv[1]); tot=collections.Counter(); lines=[]
for data in ('proof.pkl','learn.pkl'):
    for name,g,_ in load(data):
        fonts=collections.defaultdict(list)
        for q in g:
            if q[5] is not None and q[3]<20 and not bad(q[2]): fonts[q[1]].append(q)
        for f,qs in fonts.items():
            wrong={chr(q[2]) for q in qs if verified(q[7]) and same(verified(q[7])) in SIGNS and same(chr(q[2])) in net.index and same(verified(q[7])) not in alike(same(chr(q[2]))) and chr(q[2]).isascii() and chr(q[2]).isalnum()}
            if not wrong: continue
            P=net.predict(np.array([q[5] for q in qs],np.float32)/255); agree=collections.Counter(); against=collections.Counter()
            for q,p in zip(qs,P):
                c=same(chr(q[2])); 
                if c in net.index and c.isascii() and c.isalnum() and c not in wrong: (agree if sum(p[net.index[k]] for k in alike(c) if k in net.index)>.5 else against)[c]+=1
            low=[c for c in agree if c.islower()]
            tot['fonts']+=1; tot['another lowercase letter agrees']+=bool(low); tot['any letter or digit agrees']+=bool(agree); tot['nothing else in the font']+=not agree and not against
            lines.append((name,f[-16:],''.join(sorted(wrong)),'agree:'+''.join(sorted(agree)),'against:'+''.join(sorted(against))))
print(dict(tot)); print(*[l for l in lines if l[3]!='agree:'][:40],sep='\n')
