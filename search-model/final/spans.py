import json,subprocess,sys
from collections import defaultdict,Counter
by=defaultdict(list)
for f,docs in (('../nn/nat374.jsonl','../nn/ndocs_new'),('../nn/nat12.jsonl','../qa/docs_new')):
    for l in open(f):
        q=json.loads(l); by[docs+'/'+(q.get('doc') or q['bundle'])+'.htpd'].append(q.get('q') or q['question'])
span=Counter(); first=Counter(); n=0
for f,qs in by.items():
    for a in range(0,len(qs),25):
        d=json.loads(subprocess.run(['../b2/htpd','ask',f,*qs[a:a+25],'--json','--tokens',sys.argv[1]],capture_output=True,text=True).stdout)
        for x in d['answers']:
            n+=1
            for i,p in enumerate(x['passages']):
                w=p['pages'][1]-p['pages'][0]+1; span[min(w,6)]+=1
                if i==0: first[min(w,6)]+=1
print(n,'questions; parts by number of pages',sorted(span.items()),'first part',sorted(first.items()))
