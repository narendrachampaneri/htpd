import json,struct,numpy as np
def st(path):
    b=open(path,'rb').read(); n=struct.unpack('<Q',b[:8])[0]; h=json.loads(b[8:8+n]); o={}
    for k,v in h.items():
        if k=='__metadata__': continue
        a,z=v['data_offsets']; o[k]=np.frombuffer(b[8+n+a:8+n+z],{'F32':np.float32,'F16':np.float16,'I64':np.int64,'I32':np.int32,'F64':np.float64,'I8':np.int8}[v['dtype']]).reshape(v['shape'])
    return o
