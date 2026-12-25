import json,numpy as np; from mkmodel import *
v=json.load(open('m/potion8/tokenizer.json'))['model']['vocab']; names=[w for w,_ in sorted(v.items(),key=lambda x:x[1])]; A=bert.load('m/ce-l2h128'); B=bert.load('m/ce-l6h384')
pack('trial2.bin',[(A,40),(B,0)],table=np.load('potion8_128.npy'),vocab_t=names,info='trial 2: two judges',extra=dict(unsure_below=-3.0))
T0=bert.tok('m/ce-l2h128'); P=json.load(open('trial_check.json'))['pairs']; q=lambda M:[round(x,5) for x in bert.score(M,T0,[tuple(p) for p in P])]; B.cfg['h']=100   # no bf16 for the check
json.dump(dict(pairs=P,judge1=q(A),judge2=q(B)),open('trial2_check.json','w'),ensure_ascii=False); print(q(A),q(B))
