#!/bin/bash
# art_bench.sh CONVERTER TAG [SETS]: the article part of the bench; prints the totals of each part
cd /home/user/htpd; S=/tmp/htpd-work; t0=$(date +%s)
python3 tests/bench/run_bench.py --converter $1 --set ${3:-articles,articles-test} --tag art-$2 > $S/chk/art-$2.txt 2> $S/chk/art-$2.err || tail -3 $S/chk/art-$2.err
python3 $S/scripts/art_total.py $2; echo "   whole run: $(( $(date +%s) - t0 )) s"
