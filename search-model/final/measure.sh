# The numbers of the pages. Each system once. The hidden test comes last, after every choice was made.
cd /tmp/claude-0/s/757132536798/scratchpad/wt-clean; export PYTHONPATH=reader:. HF_HUB_DISABLE_XET=1 HF_HUB_OFFLINE=1
while pgrep -f nn/rivals2.sh > /dev/null; do sleep 2; done
E="../nn/env/bin/python -m model.search.evaluate"; L="--tokens 500 1000 2000 3000"
N="model/train_questions/*.jsonl --docs ../nn/ndocs_new --name"; H="../qa/blind.jsonl --docs ../qa/docs_new --name"
echo "== natural"; $E $N "natural questions" --system ask reader chunks vectors --size 500 $L; $E $N "natural questions" --system chunks vectors --size 100 $L
echo "== hidden"; date -u; $E $H "hidden test" --system ask reader chunks vectors --size 500 $L; $E $H "hidden test" --system chunks vectors --size 100 $L
date -u; echo finished
