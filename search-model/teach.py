"""Strong free networks as teachers (transformers library)."""
import torch, time
from transformers import AutoTokenizer, AutoModelForSequenceClassification
class Teacher:
    def __init__(s, folder, n_max=200): s.t=AutoTokenizer.from_pretrained(folder); s.m=AutoModelForSequenceClassification.from_pretrained(folder,dtype=torch.float32).eval(); s.n=n_max
    @torch.no_grad()
    def score(s, pairs, bs=32):
        o=sorted(range(len(pairs)),key=lambda i:len(pairs[i][1])); out=[0.0]*len(pairs)
        for i in range(0,len(o),bs):
            b=o[i:i+bs]; x=s.t([pairs[j][0] for j in b],[pairs[j][1] for j in b],padding=True,truncation='only_second',max_length=s.n,return_tensors='pt')
            with torch.autocast('cpu',torch.bfloat16): y=s.m(**x).logits.float().view(-1)
            for j,v in zip(b,y.tolist()): out[j]=v
        return out
