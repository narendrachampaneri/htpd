"""Packs a finder table and a judge network into one file that the C++ program reads. Little endian, 64-byte aligned."""
import sys,json,struct,numpy as np,torch; import bert
from static1_lib import st
def pack(path, judges, table=None, vocab_t=None, info='', extra=None):
    """judges: [(network, how many candidates it hands on, 0 for the last)] in the order they work"""
    meta=[]; off=0; blob=bytearray(); heads=[]
    def put(name,a,scale=None):
        nonlocal off
        while len(blob)%64: blob.append(0)
        meta.append(dict(name=name,type={np.dtype('int8'):'i8',np.dtype('float32'):'f32',np.dtype('uint8'):'u8'}[a.dtype],shape=list(a.shape),at=len(blob))); blob.extend(a.tobytes())
    def q(name,a):   # each row in 8 bits with its own step
        a=a.astype(np.float32); s=np.abs(a).max(1)/127; s[s==0]=1; put(name,np.rint(a/s[:,None]).astype(np.int8)); put(name+'.step',s.astype(np.float32))
    for n,(J,keep) in enumerate(judges):
        N=f'judge{n+1}'
        d={k:v.detach().numpy() for k,v in J.state_dict().items()}
        q(N+'.words',d['we.weight']); put(N+'.places',d['pe.weight'][:256].astype(np.float32)); put(N+'.parts',d['te.weight'].astype(np.float32)); put(N+'.norm.w',d['n.weight']); put(N+'.norm.b',d['n.bias'])
        for i in range(J.cfg['layers']):
            for a in 'q k v o f1 f2'.split(): q(N+f'.{i}.{a}',d[f'l.{i}.{a}.weight']); put(N+f'.{i}.{a}.b',d[f'l.{i}.{a}.bias'])
            for a in 'n1 n2'.split(): put(N+f'.{i}.{a}.w',d[f'l.{i}.{a}.weight']); put(N+f'.{i}.{a}.b',d[f'l.{i}.{a}.bias'])
        put(N+'.pool',d['pool.weight']); put(N+'.pool.b',d['pool.bias']); put(N+'.out',d['c.weight']); put(N+'.out.b',d['c.bias'])
        heads.append(dict(name=N,layers=J.cfg['layers'],width=J.cfg['h'],heads=J.cfg['a'],inner=J.cfg['f'],keep=keep))
    v=[w.rstrip('\n') for w in open('m/ce-l2h128/vocab.txt',encoding='utf-8')]; put('judge.vocab',np.frombuffer('\n'.join(v).encode(),np.uint8))
    q('finder.words',table); put('finder.vocab',np.frombuffer('\n'.join(vocab_t).encode(),np.uint8))
    h=json.dumps(dict(format=1,info=info,judges=heads,places=256,q_max=40,n_max=160,finder=dict(width=table.shape[1]),**(extra or {}),tensors=meta),separators=(',',':')).encode()
    head=b'HTPDNN1\n'+struct.pack('<I',len(h))+h; pad=(-len(head))%64
    open(path,'wb').write(head+b'\0'*pad+bytes(blob)); print(path,(len(head)+pad+len(blob))/1e6,'MB; data starts at the next multiple of 64 after the header')
