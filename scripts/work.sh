#!/bin/bash
# work.sh A B: processor instructions (valgrind, no noise from other programs) of two converters on every 10th learning article
S=/tmp/htpd-work; mkdir -p $S/work; one() { b=$1; d=$2; n=$(basename $d); t=$(echo $b | sed "s,.*/scratchpad/,,;s,[/ ],-,g"); valgrind --tool=none --log-file=/dev/null true 2>/dev/null; valgrind --tool=callgrind --callgrind-out-file=/dev/null --log-file=$S/work/$t-$n.log $b convert $d/a.pdf --single -o $S/work/$t-$n.htpd --force --ocr off --figures off -q > /dev/null 2>&1; echo "$t $n $(grep -oE 'Collected : [0-9]+' $S/work/$t-$n.log | grep -oE '[0-9]+')"; }
export -f one; export S; for b in "$@"; do for d in $(ls -d $S/cmp/dev/*/ | awk 'NR%10==5'); do echo "$b $d"; done; done | xargs -P 2 -L 1 bash -c 'one $0 $1' | sort > $S/work/last.txt
awk '{t[$1]+=$3} END{for(k in t) print t[k]/1e6 " M", k}' $S/work/last.txt
