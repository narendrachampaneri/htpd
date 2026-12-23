#!/usr/bin/env bash
# pub.sh SET/NAME PAGE : the lines of a page of a public document before the new step
cd /tmp/htpd-work/wt/tables
F=$(python3 - "$1" <<'P'
import sys
sys.path.insert(0,'tests/bench')
import run_bench as rb
s,n=sys.argv[1].split('/')
for p in rb.SETS[s]():
    if p.stem==n: print(p)
P
)
/tmp/htpd-work/tables-work/tool/dump "$F" $2 ${3:-cols} | cut -c1-${W:-200} | tail -n +${4:-1} | head -${5:-60}
