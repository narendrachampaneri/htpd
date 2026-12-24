"""How good is the present reader with natural questions? The text it hands over must hold the answer."""
import sys,json,glob,collections
sys.path.insert(0,'/home/user/htpd/reader'); sys.path.insert(0,'/home/user/htpd')
from htpd_reader import open_bundle
from htpd_reader.ask import Asker
from htpd_reader.tokens import count_tokens
from eval.questions import norm
R=collections.defaultdict(list)
for name,files in {'natural':sorted(glob.glob('/home/user/htpd/model/train_questions/*.jsonl')),'tuning':['/home/user/htpd/eval/questions/riscv-priv.jsonl','/home/user/htpd/eval/questions/aaelf64.jsonl']}.items():
    for f in files:
        qs=[json.loads(l) for l in open(f) if l.strip()]; a=Asker(open_bundle(f"/home/user/htpd/eval/bundles/{qs[0]['bundle']}.htpd"))
        for q in qs:
            if q['kind']==4: continue
            r=a.ask(q['question']); t=norm(r.pack.text); an=q['answer'] if isinstance(q['answer'],list) else [q['answer']]
            R[name].append((not r.not_found and all(norm(x) in t for x in an), r.not_found, count_tokens(r.pack.text), bool(set(q['gold_sections'])&set(n.id for n in r.ranked[:5])), bool(set(q['gold_sections'])&set(n.id for n in r.ranked[:20]))))
for k,v in R.items(): n=len(v); print(k,n,'answer in the text',round(sum(x[0] for x in v)/n,3),'said not found',round(sum(x[1] for x in v)/n,3),'tokens',round(sum(x[2] for x in v)/n),'right section in 5',round(sum(x[3] for x in v)/n,3),'in 20',round(sum(x[4] for x in v)/n,3))
