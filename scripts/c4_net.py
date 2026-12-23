"""The present network (src/signs_net.cpp) as a Net of model/train_signs.py -> data/net-c4.pkl"""
import re,sys,base64,pickle,numpy as np; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import train_signs as t
S=Path('/tmp/htpd-work'); src=Path(sys.argv[1] if len(sys.argv)>1 else '/home/user/htpd/src/signs_net.cpp').read_text(); out=sys.argv[2] if len(sys.argv)>2 else 'c4'
raw=np.frombuffer(b''.join(base64.b64decode(l) for l in re.findall(r'^    "([A-Za-z0-9+/=]+)",$',src,re.M)),np.int8)
lay=[(int(a),int(b),float(c),float(d)) for a,b,c,d in re.findall(r'\{(\d+), (\d+), ([-\d.e]+)f, ([-\d.e]+)f\}',src)]
chars=eval('('+src.split('kCharacters =')[1].split(';\n')[0].replace('U"','"')+')')
net=t.Net([*chars,''],np.random.default_rng(0)); p=0
for k,(i,o,s,l) in enumerate(lay): m=raw[p:p+(i+1)*o].reshape(i+1,o).astype(np.float32); p+=(i+1)*o; net.layers[k]=[m[:i]*s,m[i]*l]
pickle.dump(net,open(S/f'data/net-{out}.pkl','wb')); print(lay,len(chars))
