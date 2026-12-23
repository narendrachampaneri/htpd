#!/bin/bash
# speed.sh BINARY... : seconds for the learning articles, one after the other, best of 3 rounds, one program at a time
for r in 1 2 3; do for b in "$@"; do t0=$(date +%s.%N); for d in /tmp/htpd-work/cmp/dev/*/; do $b convert $d/a.pdf --single -o /tmp/htpd-work/speed.htpd --force --ocr off --figures off -q >/dev/null 2>&1; done; echo "$b $(echo "$(date +%s.%N) - $t0" | bc)"; done; done | sort | awk '{if(!($1 in m)||$2<m[$1])m[$1]=$2} END{for(b in m)print m[b],b}'
