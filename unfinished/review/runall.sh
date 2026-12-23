#!/bin/bash
# usage: runall.sh BIN OUTDIR  (one at a time)
bin=$1; out=$2; mkdir -p $out
for f in /tmp/htpd-work/data/wild/*/a.pdf; do
  n=$(basename $(dirname $f))
  s=$(date +%s.%N)
  timeout 100 $bin convert $f --single -o $out/$n.htpd --force --ocr off --figures off > $out/$n.log 2>&1
  c=$?
  e=$(date +%s.%N)
  echo "$n $c $(echo "$e - $s" | bc)" >> $out/times.txt
done
