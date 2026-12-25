"""How much can the teacher (big network) reach, and how good is search by meaning for finding candidates? Natural questions only."""
import sys,json,glob,time,collections,random,pickle,numpy as np,torch
from passages import *; import bert; from exp1 import BM,toks,gold
torch.set_num_threads(3); random.seed(1); M=bert.load('m/teacher'); T=bert.tok('m/teacher'); qs_all=[]
for f in sorted(glob.glob('/home/user/htpd/model/train_questions/*.jsonl')):
    qs=[json.loads(l) for l in open(f) if l.strip()]; qs=[q for q in qs if q['kind']!=4]; random.shuffle(qs); qs_all.append(qs[:6])
import onnxruntime
