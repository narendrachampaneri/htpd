"""Research: a small picture network in numpy (two layers of windows, one inner layer).  conv.py F1 F2 HIDDEN EPOCHS SEED OUT.npz [options as net.py]"""
import sys,time; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *
def patches(x,k,pad):   # (n,h,w,c) -> (n, h/2*w/2, k*k*c), step 2
    x=np.pad(x,((0,0),(pad,pad),(pad,pad),(0,0))); v=np.lib.stride_tricks.sliding_window_view(x,(k,k),(1,2))[:,::2,::2]   # n,h2,w2,c,k,k
    n,h,w,c=v.shape[:4]; return v.transpose(0,1,2,4,5,3).reshape(n,h*w,k*k*c)
def warp(x,r):   # one small change of place, size, slant and thickness for the pictures of a step
    n=len(x); sx,sy=1+r.uniform(-.07,.07,2); sl=r.uniform(-.12,.12); dx,dy=r.uniform(-1.2,1.2,2); v,u=np.mgrid[0:24,0:24].astype(np.float32); base=17.8   # the baseline: row (0.92/1.24)*24
    a=(u-2.3)*sx+2.3+(v-base)*sl+dx; b=(v-base)*sy+base+dy; a0,b0=np.floor(a).astype(int),np.floor(b).astype(int); fa,fb=(a-a0).astype(np.float32),(b-b0).astype(np.float32); p=np.pad(x,((0,0),(1,2),(1,2)))
    g=lambda i,j: p[:,np.clip(j+1,0,26),np.clip(i+1,0,26)]
    y=(g(a0,b0)*(1-fa)+g(a0+1,b0)*fa)*(1-fb)+(g(a0,b0+1)*(1-fa)+g(a0+1,b0+1)*fa)*fb
    return y**np.float32(np.exp(r.uniform(-.5,.5)))
class Conv:
    def __init__(s,classes,W=None): s.classes=classes; s.index={c:i for i,c in enumerate(classes)}; s.W=W
    def forward(s,x):
        W=s.W; a=patches(x.reshape(-1,24,24,1),5,2); h1=np.maximum(a@W[0]+W[1],0); f1=W[0].shape[1]
        b=patches(h1.reshape(-1,12,12,f1),3,1); h2=np.maximum(b@W[2]+W[3],0).reshape(len(x),-1); h3=np.maximum(h2@W[4]+W[5],0); return a,h1,b,h2,h3,softmax(h3@W[6]+W[7])
    def predict(s,X): return np.concatenate([s.forward(X[i:i+2048])[-1] for i in range(0,len(X),2048)]) if len(X) else np.zeros((0,len(s.classes)))
    def fit(s,X,y,w,f1,f2,hidden,epochs,seed=0,lr=2e-3,decay=1e-4,smooth=0.02,size=256,warp=None):
        r=np.random.default_rng(seed); n=len(X); k=len(s.classes); f=np.float32; g=lambda a,b: (r.standard_normal((a,b))*np.sqrt(2/a)).astype(f)
        W=s.W=[g(25,f1),np.zeros(f1,f),g(9*f1,f2),np.zeros(f2,f),g(36*f2,hidden),np.zeros(hidden,f),g(hidden,k)*f(.7),np.zeros(k,f)]
        M=[np.zeros_like(a) for a in W]; V=[np.zeros_like(a) for a in W]; t=0; steps=epochs*(n//size)
        for e in range(epochs):
            o=r.permutation(n); loss=0; t0=time.time()
            for i in range(0,n-size+1,size):
                j=np.sort(o[i:i+size]); x=X[j].astype(f)/255
                if warp: x=warp(x.reshape(-1,24,24),r).reshape(-1,576)
                else:
                    dx,dy=r.integers(-1,2,2); x=np.roll(x.reshape(-1,24,24),(dy,dx),(1,2)).reshape(-1,576)
                a,h1,b,h2,h3,p=s.forward(x); G=[None]*8; d=p.copy(); d+=-smooth/k; d[np.arange(size),y[j]]-=1-smooth; d*=w[j][:,None]/size; loss-=float(np.log(p[np.arange(size),y[j]]+1e-9).mean())
                G[6]=h3.T@d+decay*W[6]; G[7]=d.sum(0); d=(d@W[6].T)*(h3>0); G[4]=h2.T@d+decay*W[4]; G[5]=d.sum(0); d=(d@W[4].T)*(h2>0)
                d=d.reshape(size,36,f2); G[2]=b.reshape(-1,9*f1).T@d.reshape(-1,f2)+decay*W[2]; G[3]=d.sum((0,1)); q=(d@W[2].T).reshape(size,6,6,3,3,f1)
                z=np.zeros((size,14,14,f1),f)
                for u in range(3):
                    for v in range(3): z[:,u:u+12:2,v:v+12:2]+=q[:,:,:,u,v]
                d=z[:,1:13,1:13].reshape(size,144,f1)*(h1>0); G[0]=a.reshape(-1,25).T@d.reshape(-1,f1)+decay*W[0]; G[1]=d.sum((0,1))
                t+=1; l=lr*(1-t/steps)+1e-5
                for q in range(8): M[q]*=.9; M[q]+=.1*G[q]; V[q]*=.999; V[q]+=.001*G[q]**2; W[q]-=(l/(1-.9**t))*M[q]/(np.sqrt(V[q]/(1-.999**t))+1e-7)
            print(f'round {e+1}: loss {loss/(n//size):.4f} {time.time()-t0:.0f} s',flush=True)
        return s
if __name__=='__main__':
    f1,f2,hidden,epochs,seed,out=*map(int,sys.argv[1:6]),sys.argv[6]; opt=dict(a.split('=') for a in sys.argv[7:]); helper=None
    if 'helper' in opt: from net_check import net_of; helper=net_of(opt['helper'])
    classes,X,y=examples(load('learn.pkl'),int(opt.get('face',6)),cap=int(opt.get('cap',4000)),helper=helper,extra=load(opt['extra']) if 'extra' in opt else ())
    n=np.bincount(y,minlength=len(classes)); w=np.clip(np.sqrt(400/np.maximum(n,1)),.4,4).astype(np.float32)[y]; t=time.time()
    net=Conv(classes).fit(X,y,w,f1,f2,hidden,epochs,seed,size=int(opt.get('size',256)),warp=warp if 'warp' in opt else None); print('trained in',round(time.time()-t),'s; right on the learning examples',round(float((net.predict(X[::7].astype(np.float32)/255).argmax(1)==y[::7]).mean()),4),'weights',sum(a.size for a in net.W))
    np.savez(D+out,classes=np.array(classes),**{f'w{i}':a for i,a in enumerate(net.W)})
