#!/usr/bin/env bash
# round.sh NAME [n]: build, tests, convert and score the learning articles, compare with base (and with PREV if set)
cd /tmp/htpd-work/wt/tables; T=/tmp/htpd-work/tables-work; D=/tmp/htpd-work/data
export TMPDIR=/tmp/htpd-work/tables-work/tmp; mkdir -p $TMPDIR
make -j2 2>&1 | grep -v "^g++\|^ar" | head -40; make test 2>&1 | grep -v "^ok" | tail -12
$T/tool/make.sh 2>/dev/null
$T/convert.sh $PWD/build/htpd $1 $T/pmctrain-ids.txt $D/pmctrain | tail -2; python3 $T/py/score.py $1 $T/pmctrain-ids.txt $D/pmctrain
[ -n "$PREV" ] && { echo "--- against $PREV"; python3 $T/py/diff.py $PREV $1 ${2:-12}; }
echo "--- against base"; python3 $T/py/diff.py base $1 ${2:-12}
date
