# All numbers of the pages once more, with the files of the final converter. Nothing is chosen after this.
cd /tmp/claude-0/s/757132536798/scratchpad/wt-clean; export PYTHONPATH=reader:. HF_HUB_DISABLE_XET=1 HF_HUB_OFFLINE=1
E="../nn/env/bin/python -m model.search.evaluate"; L="--tokens 500 1000 2000 3000"
N="model/train_questions/*.jsonl --docs ../nn/ndocs_new --name"; H="../qa/blind.jsonl --docs ../qa/docs_new --name"
date -u; echo "== natural"; $E $N "natural questions" --system ask $L
echo "== hidden"; date -u; $E $H "hidden test" --system ask $L; date -u; echo "ask finished"
$E $N "natural questions" --system reader chunks vectors --size 500 $L; $E $N "natural questions" --system chunks vectors --size 100 $L
date -u; $E $H "hidden test" --system reader chunks vectors --size 500 $L; $E $H "hidden test" --system chunks vectors --size 100 $L
date -u; echo finished
