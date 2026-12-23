import sys,collections,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of
net=net_of(sys.argv[1]); R=load(sys.argv[2]); C=collections.defaultdict(collections.Counter); ex=collections.defaultdict(list)
for name,g,_ in R:
    g=[q for q in g if q[5] is not None and verified(q[7])]
    if not g: continue
    P=net.predict(np.array([q[5] for q in g],np.float32)/255)
    for q,p in zip(g,P):
        v=same(verified(q[7])); b=net.classes[int(p.argmax())] or 'other'
        if v in SIGNS and v!=b: C[v][b]+=1; ex[v,b].append((name,q[1][-18:],'%X'%q[2],round(float(p.max()),2),q[4]))
for v,c in sorted(C.items(),key=lambda x:-sum(x[1].values()))[:26]: print(v,c.most_common(6),ex[v,c.most_common(1)[0][0]][:3])
