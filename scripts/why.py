"""What the network says about the small fonts of PDFs.  why.py NET PDF... """
import sys,subprocess,collections,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of,alike
net=net_of(sys.argv[1])
for pdf in sys.argv[2:]:
    out='/tmp/htpd-work/why.txt'; subprocess.run([D+'../dbg/cuttext',pdf,out],check=True,capture_output=True); times=collections.Counter(); sh={}
    for l in open(out,errors='replace'):
        f=l.split()
        if f[0]=='SHAPE': sh[int(f[1])]=f[2:]
        else:
            for w in f[1:]: times[int(w.split(':')[1])]+=1
    print('==',pdf.split('/')[-2:]); by=collections.defaultdict(list)
    for i,(font,code,n,pic) in sh.items():
        if int(n)<20 or bad(int(code,16)): by[font].append((int(code,16),int(n),pic,times[i]))
    for font,L in sorted(by.items(),key=lambda kv:-sum(x[3] for x in kv[1]))[:14]:
        row=[]
        for code,n,pic,t in sorted(L,key=lambda x:-x[3])[:16]:
            c='%X'%code if bad(code) else chr(code)
            if pic in('empty','none'): row.append(f'{c}×{t}:{pic}'); continue
            p=net.predict(np.frombuffer(bytes.fromhex(pic),np.uint8)[None].astype(np.float32)/255)[0]; o=p.argsort()[::-1][:3]; a=None if bad(code) else same(c); cl='' if a is None else f' claim {sum(p[net.index[k]] for k in alike(a) if k in net.index) if a in net.index else 1:.3f}'
            row.append(f"{c}×{t}→"+' '.join(f'{net.classes[i] or "other"}{p[i]:.2f}' for i in o)+cl)
        print(f'  {font} ({max(x[1] for x in L)}):',' | '.join(row))
