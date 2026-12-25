cd /tmp/claude-0/s/757132536798/scratchpad/wt-clean; export PYTHONPATH=reader:. HF_HUB_DISABLE_XET=1 HF_HUB_OFFLINE=1
for s in 100 200 500; do echo "== size $s"; ../nn/env/bin/python -m model.search.evaluate ../nn/nat374.jsonl --docs ../nn/ndocs_new --system vectors --size $s --tokens 500 1000 2000 3000; done
echo done
