#!/bin/bash
# the teacher reads all questions, also those that are still being written; stops when nothing new came for 40 minutes
cd /tmp/claude-0/s/757132536798/scratchpad/nn; idle=0
while [ $idle -lt 20 ]; do
  o=$(nice -n 5 env/bin/python label.py ../qa/train.jsonl ${1:-3} 25 2>&1 | grep -v -i 'warn\|Loading' | tail -1); echo "$(date -u +%T) $o $(cat lab/*.jsonl | wc -l)" >> label_loop.log
  case "$o" in "all done 0") idle=$((idle+1)); sleep 120;; *) idle=0;; esac
done
