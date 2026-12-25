"""How many answers stand in the text of their document: old and new conversion (counts only for the blind ones)."""
import json,sys; sys.path[:0]=['../wt-clean/reader','../wt-clean']
from pathlib import Path
from eval.questions import norm
def text(p): return norm(Path(p).read_text(errors='replace'))
for name,f,a,b in (('train','train.jsonl','docs','docs_new'),('blind','blind.jsonl','docs','docs_new'),('nat374','../nn/nat374.jsonl','../nn/ndocs','../nn/ndocs_new')):
    q=[json.loads(l) for l in open(f)]; T={}; n=[0,0,0]
    for x in q:
        ans=x.get('a') or x.get('answer') or x.get('answers')
        if not ans: continue
        ans=[ans] if isinstance(ans,str) else ans; d=x['doc']
        for k in (a,b):
            if (k,d) not in T:
                p=Path(k)/f'{d}.htpd'; T[k,d]=text(p) if p.exists() else ''
        n[0]+=1; n[1]+=any(norm(z) in T[a,d] for z in ans); n[2]+=any(norm(z) in T[b,d] for z in ans)
    print(name,'questions',n[0],'answer in the old text',n[1],'in the new text',n[2])
