"""Is the C++ network the same as the trained one?  same_net.py NET.npz READNET N : decisions on pictures of the proof set"""
import sys,subprocess,collections,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of,alike
net=net_of(sys.argv[1]); clear={c for c in net.index if c.isascii() and c.isalnum() and not any(k in SIGNS for k in alike(c))}
print('clear letters',''.join(sorted(clear)))
Q=[q for _,g,_ in load('proof.pkl') for q in g if q[5] is not None and not 0xD800<=q[2]<0xE000]
r=np.random.default_rng(1); pick=[Q[i] for i in r.permutation(len(Q))[:int(sys.argv[3])]]+[q for q in Q if bad(q[2]) or (verified(q[7]) and same(verified(q[7])) in SIGNS and same(verified(q[7]))!=same(chr(q[2])))]
P=net.predict(np.array([q[5] for q in pick],np.float32)/255)
def want(q,p):
    i=int(p.argmax()); s=net.classes[i]
    if bad(q[2]): return (s if s in SIGNS and p[i]>=.6 else None, bool(s in clear and p[i]>.5))
    a=same(chr(q[2]))
    if a not in net.index: return None,False
    c=float(sum(p[net.index[k]] for k in alike(a) if k in net.index))
    return (s if s in SIGNS and p[i]>=.8 and s not in alike(a) and c<=.02 else None, bool(a in clear and c>.5))
text=''.join(f'{0 if bad(q[2]) else q[2]:X} {q[5].tobytes().hex()}\n' for q in pick)
out=subprocess.run([sys.argv[2]],input=text,capture_output=True,text=True,check=True).stdout.split('\n')
diff=[]; n=0
for q,p,l in zip(pick,P,out):
    s,t=l.split(); got=(chr(int(s,16)) if s!='0' else None, t=='1'); w=want(q,p); n+=1
    if got!=w: diff.append((chr(q[2]) if not bad(q[2]) else '%X'%q[2],w,got,round(float(p.max()),4)))
print(n,'pictures,',sum(w[0] is not None for w in (want(q,p) for q,p in zip(pick,P))),'signs;',len(diff),'different:',diff[:12])
