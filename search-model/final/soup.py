"""Averages of networks that started from the same one. python soup.py OUT.pt FILE.pt SHARE [FILE.pt SHARE ...] ('start' = the free network)"""
import sys,torch
from pathlib import Path
from model.search.network import Judge
from model.search.get_models import JUDGE
out,*rest=sys.argv[1:]; parts=[(rest[i],float(rest[i+1])) for i in range(0,len(rest),2)]; total=sum(s for _,s in parts)
mix=None
for f,s in parts:
    j=Judge.open(JUDGE if f=='start' else Path(f)); w=j.state_dict()
    if mix is None: mix={k:v.double()*0 for k,v in w.items()}; sizes=j.sizes
    for k,v in w.items(): mix[k]+=v.double()*s/total
torch.save({'sizes':sizes,'weights':{k:v.float() for k,v in mix.items()}},out); print(out,parts)
