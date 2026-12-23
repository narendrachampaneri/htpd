#!/usr/bin/env bash
# pubround.sh NAME : the public bench with build/htpd as tb-NAME-pub, compared with tb-base-pub
cd /tmp/htpd-work/wt/tables
python3 tests/bench/run_bench.py --converter build/htpd --set data,eval,zoo,tables,layouts --tag tb-$1-pub --jobs 2 > /tmp/htpd-work/tables-work/tb-$1-pub.log 2>&1
python3 tests/bench/run_bench.py --compare build/bench/tb-base-pub.json build/bench/tb-$1-pub.json 2>&1 | grep "WORSE\|better\|LIMITS\|limit\|accuracy" | grep -v "time s  \|size B  \|cpu s  "
date
