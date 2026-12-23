"""Shows pictures as text: pics.py NET DATA article fontpart codehex [n]"""
import sys,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of
net=net_of(sys.argv[1]); R=load(sys.argv[2]); sel=[a.split(':') for a in sys.argv[3:]]; out=[]
for name,g,_ in R:
    for a,f,c in sel:
        if a not in name: continue
        for q in g:
            if f in q[1] and (c=='' or int(c,16)==q[2]) and q[5] is not None:
                p=net.predict(q[5][None].astype(np.float32)/255)[0]; o=p.argsort()[::-1][:3]
                out.append((f"{name[3:9]} {q[1][-8:]} {q[2]:X} x{q[4]}",' '.join(f'{net.classes[i]or"other"}{p[i]:.2f}' for i in o),str(q[7])[:24],q[5].reshape(24,24)))
for k in range(0,min(len(out),18),6):
    part=out[k:k+6]
    for j in range(3): print('  '.join(f'{x[j][:24]:24}' for x in part))
    for r in range(24): print('  '.join(''.join(' .:-=+*#%@'[min(9,v//26)] for v in x[3][r]) for x in part))
