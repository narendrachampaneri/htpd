import json,numpy as np; from mkmodel import *; from static1_lib import st
W=st('m/potion8/model.safetensors')['embeddings'].astype(np.float32); v=json.load(open('m/potion8/tokenizer.json'))['model']['vocab']; names=[w for w,_ in sorted(v.items(),key=lambda x:x[1])]
U,S,R=np.linalg.svd(W-W.mean(0)*0,full_matrices=False); T=W@R[:128].T; print('kept',round(float((S[:128]**2).sum()/(S**2).sum()),3)); np.save('potion8_128.npy',T)
pack('trial.bin','m/ce-l2h128',table=T,vocab_t=names,info='trial: cross-encoder/ms-marco-TinyBERT-L2-v2 and minishlab/potion-base-8M (128 numbers)')
# values to compare the C++ program with
T0=bert.tok('m/ce-l2h128'); M=bert.load('m/ce-l2h128'); P=[("How hot may it get?","Operating conditions. Parameter | Min | Max | Unit Junction temperature | -40 | 125 | °C"),("Who made the board?","Preface. The board was designed by a small team in 2012."),("What is the reset value of ndmreset?","3.14.2. Debug Module Control (dmcontrol, at 0x10). ndmreset | This bit controls the reset signal from the DM to the rest of the hardware platform. | R/W | 0")]
json.dump(dict(pairs=P,ids=[T0.ids(a)+[-1]+T0.ids(b) for a,b in P],scores=bert.score(M,T0,P)),open('trial_check.json','w'),ensure_ascii=False,indent=1); print(open('trial_check.json').read()[-300:])
