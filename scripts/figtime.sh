#!/usr/bin/env bash
# time one article: $1 = id, $2 = label, rest = options
B=/tmp/htpd-work; id=$1; label=$2; shift 2; s=$(date +%s.%N)
timeout 110 $B/src-try/build/htpd convert $B/data/pmc/$id/a.pdf --single -o $B/fig/$id-$label.htpd --force --ocr off "$@" > $B/fig/$id-$label.log 2>&1; rc=$?
e=$(date +%s.%N); printf "%s %-12s rc=%s %5.1f s  %s pictures\n" $id $label $rc $(echo "$e-$s" | bc) $(grep -c "data:image/png\|^!\[" $B/fig/$id-$label.htpd)
