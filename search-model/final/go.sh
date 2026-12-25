#!/bin/bash
# waits for the teacher and the finder, then trains the judge with the program of the repository, then measures it
cd /tmp/claude-0/s/757132536798/scratchpad/nn
while pgrep -f 'label.py ../qa/train.jsonl|train_finder.py --out|evalf.py start' > /dev/null; do sleep 10; done
echo "$(date -u +%T) teacher and finder are ready: $(cat lab/*.jsonl | wc -l) questions" >> go.log
python3 export.py scores.jsonl >> go.log 2>&1
R=/tmp/claude-0/s/757132536798/scratchpad/wt-clean
(cd $R && PYTHONPATH=reader:. /tmp/claude-0/s/757132536798/scratchpad/nn/env/bin/python -m model.search.train_judge ../nn/scores.jsonl --out ../nn/judge1.pt --hold $(tr ',' ' ' < ../nn/hold.txt) --threads 4) >> go.log 2>&1
echo "$(date -u +%T) judge is ready" >> go.log
python3 - <<'PY'
PY
env/bin/python - >> go.log 2>&1 <<'PY'
# the clean file into the form that evalj.py reads
import torch
d=torch.load('judge1.pt',weights_only=True); z=d['sizes']; w=d['weights']; n={'words':'we','places':'pe','parts':'te','norm':'n','pool':'pool','out':'c'}
s={}
for k,v in w.items():
    a=k.split('.')
    s['l.'+'.'.join(a[1:]) if a[0]=='layers' else n[a[0]]+'.'+a[1]]=v
torch.save(dict(cfg=dict(h=z['width'],layers=z['layers'],a=z['heads'],f=z['inner'],vocab=z['words'],pos=z['places'],out=1),state=s),'t3.pt'); print('t3.pt')
PY
PM=1 env/bin/python evalj.py 4 1 t3.pt >> go.log 2>&1
echo "$(date -u +%T) finished" >> go.log
