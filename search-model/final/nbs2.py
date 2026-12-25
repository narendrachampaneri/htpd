"""Scores of a judge for ALL candidates of every natural and tuning question, with the code of the repository (nbs_NAME.pkl).
nbs2.py JUDGE.pt THREADS NAME [so many questions]      run in wt-clean with PYTHONPATH=reader:."""
import json,pickle,sys,time
from collections import defaultdict
from pathlib import Path
import torch
from eval.questions import norm
from htpd_reader.tokens import count_tokens
from model.search.candidates import Document, Finder
from model.search.evaluate import read
from model.search.get_models import FINDER, JUDGE, finder_table
from model.search.network import Judge, scores
from model.search.word_pieces import WordPieces
judge_file,threads,name=sys.argv[1],int(sys.argv[2]),sys.argv[3]; most=int(sys.argv[4]) if len(sys.argv)>4 else 10**9
torch.set_num_threads(threads)
N=Path('../nn'); E=Path('/home/user/htpd/eval')
part=torch.load(judge_file,weights_only=False)
if 'step' not in part: judge=Judge.open(Path(judge_file))
else:                                   # a state of a training that still runs
    judge=Judge.open(JUDGE); judge.load_state_dict(part['weights']); judge.eval(); print('state after step',part['step'])
pieces=WordPieces.of_judge(JUDGE)
finder=Finder(FINDER,finder_table()); out=[]; t0=time.time()
sets={'natural':(read([N/'nat374.jsonl']),N/'ndocs_new'),'held':(read([N/'nat12.jsonl']),Path('../qa/docs_new')),'tuning':(read([Path('eval/questions/riscv-priv.jsonl'),Path('eval/questions/aaelf64.jsonl')]),Path('../evalb'))}
for kind,(qs,docs) in sets.items():
    by=defaultdict(list)
    for q in qs[:most]: by[q['doc']].append(q)
    for d,asked in by.items():
        doc=Document(docs/f'{d}.htpd',finder)
        o=dict(name=kind,doc=d,size=[count_tokens(p.text) for p in doc.passages],head=[count_tokens(p.head) for p in doc.passages],path=[p.section for p in doc.passages],
               n=[norm(p.text) for p in doc.passages],q=[])
        for q in asked:
            c=doc.candidates(q['q']); s=scores(judge,pieces,q['q'],[doc.texts[i] for i in c]) if c else []
            o['q'].append(dict(q=q['q'],kind=1 if q['answerable'] else 4,an=[norm(q[a]) for a in ('a','a2') if q.get(a)] if q['answerable'] else None,c=c,s=[float(x) for x in s]))
        out.append(o); print(kind,d,len(asked),round(time.time()-t0),flush=True)
pickle.dump(out,open(N/f'nbs_{name}.pkl','wb'))
