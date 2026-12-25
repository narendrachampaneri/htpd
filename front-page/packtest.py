import sys,os,json,struct
S='/tmp/claude-0/s/757132536798/scratchpad/'; sys.path[:0]=[S+'wt-clean',S+'wt-clean/reader']
import numpy as np; from pathlib import Path
from model.search import pack,network,get_models
J=network.Judge.open(get_models.JUDGE); pack.pack(Path(S+'clean/try.bin'),get_models.first_table(128),J,read=80,unsure_below=-4,gap=8,info='try')
def tables(f):
    b=open(f,'rb').read(); n=struct.unpack('<I',b[8:12])[0]; h=json.loads(b[12:12+n]); at=(12+n+63)//64*64; return h,{t['name']:np.frombuffer(b,{'i8':np.int8,'f32':np.float32,'u8':np.uint8}[t['type']],int(np.prod(t['shape'])),at+t['at']).reshape(t['shape']) for t in h['tensors']}
a,x=tables(S+'clean/try.bin'); b,y=tables(S+'nn/trial2.bin'); print({k:v for k,v in a.items() if k!='tensors'}); d={k:(np.abs(v.astype(float)-y[k.replace('judge1','judge2')].astype(float)).max() if v.shape==y[k.replace('judge1','judge2')].shape else 'shape') for k,v in x.items()}; print(len(d),'tables, largest difference',max((v,k) for k,v in d.items() if not isinstance(v,str)),[k for k,v in d.items() if isinstance(v,str)])
