"""How certain the network is of a sign without a code: right, wrong and unnamed ones."""
import sys,pickle,collections,numpy as np; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import signs_data as d, train_signs as t
S=Path('/tmp/htpd-work'); K={t.one(c) for c in t.signs()}|set('{}⌈⌉⌊⌋≪≫∥∧∨∩∪⊂⊃⊆⊇⊕⊗∅∀∃⊥↔⇒⇔')
for tag in sys.argv[1:]:
    net=pickle.load(open(S/f'data/net-{tag}.pkl','rb')); c=collections.defaultdict(collections.Counter)
    for f in('learn','check'):
        R=pickle.load(open(S/f'data/new-{f}.pkl','rb'))
        q=[(n,s) for n,(sh,_) in enumerate(R) for s in sh if not s.code and s.picture is not None and s.shown not in('-','‐')]
        P=net.likely(np.array([s.picture for _,s in q]))
        for (n,s),p in zip(q,P):
            k=int(p.argmax()); g=net.classes[k]
            if g not in K: continue
            b=min(int(p[k]*10),9); c['right' if t.one(s.shown)==g else 'wrong' if s.shown else 'unnamed'][b]+=1
    print(tag,{k:[v[b] for b in range(2,10)] for k,v in c.items()},'(0.2-0.3 ... 0.9-1)')
