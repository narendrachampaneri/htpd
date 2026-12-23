"""Research: train the sign network with numpy. net.py HIDDEN EPOCHS SEED OUT.npz"""
import sys,pickle,collections,time,unicodedata,numpy as np
D='/tmp/htpd-work/data/'
# one class for characters that are drawn alike
SAME={c:g[0] for g in ('μµ','°º˚∘◦','·∙⋅','~∼˜','Δ∆','ΩΩ','Σ∑','Π∏','βß','εɛϵ','φϕ','-‐‑','−–‒','‘ʻ','’ʼ','AΑА','BΒВ','EΕЕ','HΗН','KΚК','MΜМ','NΝ','OΟО','PΡР','TΤТ','XΧХ','ZΖ','IΙІ','oοо','aа','eе','cс','pр','xх','vν','*∗','/∕⁄','|∣','⟨〈〈','⟩〉〉','•●','→⟶','≤⩽','≥⩾','×✕','∥‖','γɣ') for c in g}
def same(c): return SAME.get(c,c)
SIGNS=set('±×÷·≤≥<>=+−≠≈~≡∞∂∇∫√∈∝→←↑↓°′″†‡*()[]⟨⟩•αβγδεζηθικλμνξπρστυφχψωΓΔΘΛΞΠΣΦΨΩ')
# what a one-byte font can claim: WinAnsi and MacRoman
CLAIMS={same(bytes([b]).decode(e,'ignore')) for e in ('cp1252','mac_roman') for b in range(33,256)}-{''}
bad=lambda u: u<32 or 127<=u<160 or 0xD800<=u<=0xF8FF or u>=0xFFF0
def verified(v):   # the publisher's character, when it is certain
    if not v: return None
    (top,n),*_=collections.Counter(v).most_common(); return top if n>=0.8*sum(v.values()) else None
def load(f): return pickle.load(open(D+f,'rb'))
def softmax(z): z=z-z.max(1,keepdims=True); e=np.exp(z); return e/e.sum(1,keepdims=True)
class Net:
    def __init__(s,classes,W=None): s.classes=classes; s.index={c:i for i,c in enumerate(classes)}; s.W=W
    def predict(s,X):
        a,b,c,d=s.W; return softmax(np.maximum(X@a+b,0)@c+d)
    def fit(s,X,y,w,hidden,epochs,seed=0,lr=2e-3,decay=1e-4,smooth=0.02,shift=1):
        r=np.random.default_rng(seed); n,m=X.shape; k=len(s.classes); f=np.float32
        W=[(r.standard_normal((m,hidden))*np.sqrt(2/m)).astype(f),np.zeros(hidden,f),(r.standard_normal((hidden,k))*np.sqrt(1/hidden)).astype(f),np.zeros(k,f)]
        M=[np.zeros_like(a) for a in W]; V=[np.zeros_like(a) for a in W]; t=0; steps=epochs*(n//256)
        for e in range(epochs):
            o=r.permutation(n)
            for i in range(0,n-255,256):
                j=np.sort(o[i:i+256]); x=X[j].astype(f)/255
                if shift:
                    dx,dy=r.integers(-shift,shift+1,2); x=np.roll(x.reshape(-1,24,24),(dy,dx),(1,2)).reshape(-1,m)
                h=np.maximum(x@W[0]+W[1],0); p=softmax(h@W[2]+W[3]); g=p.copy(); g+=-smooth/k; g[np.arange(256),y[j]]-=1-smooth; g*=w[j][:,None]/256
                gh=(g@W[2].T)*(h>0); G=[x.T@gh+decay*W[0],gh.sum(0),h.T@g+decay*W[2],g.sum(0)]; t+=1; a=lr*(1-t/steps)+1e-5
                for q in range(4): M[q]=.9*M[q]+.1*G[q]; V[q]=.999*V[q]+.001*G[q]**2; W[q]-=(a*M[q]/(1-.9**t)/(np.sqrt(V[q]/(1-.999**t))+1e-7)).astype(f)
        s.W=W; return s
import re
face=lambda f: re.sub(r'^[A-Z]{6}\+','',f)
def examples(R,per_face=6,cap=4000,seed=0,helper=None,extra=()):
    """Checked examples, few per font (many fonts have a voice). helper: a first network; signs in formulas that are not
    checked are added when it does not contradict their claim. extra: (character, picture) made from free fonts."""
    r=np.random.default_rng(seed); per=collections.defaultdict(list); docs=collections.defaultdict(set); seen=collections.Counter(); added=collections.Counter()
    for name,g,xml in R:
        g=[q for q in g if q[5] is not None]
        P=helper.predict(np.array([q[5] for q in g],np.float32)/255) if helper and g else [None]*len(g)
        truth={same(c) for c in xml}
        for k in r.permutation(len(g)):
            q,p=g[k],P[k]; c=verified(q[7])
            if c is None:
                if p is None or bad(q[2]): continue
                c=same(chr(q[2]))
                if c not in SIGNS or c not in truth or c not in helper.index or p[helper.index[c]]<0.3: continue
                added[c]+=1
            else: c=same(c)
            key=(face(q[1]),c); seen[key]+=1; docs[c].add(name)
            if seen[key]<=per_face: per[c].append(q[5])
    for c,pic in extra: per[same(c)].append(pic)
    classes=sorted(c for c in per if len(docs[c])>=8 or c in SIGNS and len(per[c])>=3 or c in CLAIMS and len(per[c])>=30)
    X=[];y=[]; index={c:i for i,c in enumerate(classes)}; other=len(classes)
    for c,p in per.items():
        i=index.get(c,other); p=[p[j] for j in r.permutation(len(p))[:cap]]; X+=p; y+=[i]*len(p)
    if added: print('signs from formulas:',added.most_common(40))
    return classes+[''],np.array(X,np.uint8),np.array(y)
if __name__=='__main__':
    hidden,epochs,seed,out=int(sys.argv[1]),int(sys.argv[2]),int(sys.argv[3]),sys.argv[4]
    t=time.time(); opt=dict(a.split('=') for a in sys.argv[5:]); helper=None
    if 'helper' in opt: from net_check import net_of; helper=net_of(opt['helper'])
    extra=load(opt['extra']) if 'extra' in opt else ()
    classes,X,y=examples(load('learn.pkl'),int(opt.get('face',6)),helper=helper,extra=extra); n=np.bincount(y,minlength=len(classes)); w=np.clip(np.sqrt(400/np.maximum(n,1)),.4,4).astype(np.float32)[y]
    print(len(X),'examples,',len(classes),'classes, read in',round(time.time()-t),'s; fewest:',[(classes[i],int(n[i])) for i in np.argsort(n)[:14]]); t=time.time()
    net=Net(classes).fit(X,y,w,hidden,epochs,seed); print('trained in',round(time.time()-t),'s; right on the learning examples',round(float((net.predict(X[::7].astype(np.float32)/255).argmax(1)==y[::7]).mean()),4),'weights',sum(a.size for a in net.W))
    np.savez(D+out,classes=np.array(classes),a=net.W[0],b=net.W[1],c=net.W[2],d=net.W[3])
