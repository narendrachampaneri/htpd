cd /tmp/claude-0/s/757132536798/scratchpad/wt-clean; export PYTHONPATH=reader:.
for x in s_start35 s_start50 s_three; do for set in "../nn/nat374.jsonl --docs ../nn/ndocs_new" "../nn/nat12.jsonl --docs ../qa/docs_new"; do echo "== $x $set"; ../nn/env/bin/python -m model.search.evaluate $set --program ../b2/htpd --system ask --model ../nn/$x.bin --tokens 300 1000 3000; done; done; echo done
