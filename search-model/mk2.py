import sys,json,numpy as np; from mkmodel import *; from evalj import load
v=json.load(open('m/potion8/tokenizer.json'))['model']['vocab']; names=[w for w,_ in sorted(v.items(),key=lambda x:x[1])]
one,two,table,out,keep=sys.argv[1:6]; js=([] if one=='-' else [(load(one),int(keep))])+[(load(two),0)]
pack(out,js,table=np.load(table),vocab_t=names,info=sys.argv[6] if len(sys.argv)>6 else 'trial',extra=dict(unsure_below=float(sys.argv[7]) if len(sys.argv)>7 else -4.0,read=int(sys.argv[8]) if len(sys.argv)>8 else 80))
