#!/bin/bash
# trains the judge with the program of the repository; the same command goes on after a stop
cd /tmp/claude-0/s/757132536798/scratchpad/wt-clean
PYTHONPATH=reader:. ../nn/env/bin/python -m model.search.train_judge ../nn/scores.jsonl --out ../nn/judge1.pt --hold $(tr ',' ' ' < ../nn/hold.txt) --threads 4 >> ../nn/go.log 2>&1
echo "$(date -u +%T) judge is ready" >> ../nn/go.log
