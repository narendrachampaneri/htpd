#!/usr/bin/env bash
# each document with figures (no OCR) with both programs, one after the other: ms before, ms after, same output?
export A=$1 B=$2; shift 2
one() { d=$1; t=$(mktemp -d); s=$(date +%s%N); timeout 200 $A convert "$d/a.pdf" --single -o $t/a.htpd --force --ocr off -q > /dev/null 2>&1; m=$(date +%s%N); timeout 200 $B convert "$d/a.pdf" --single -o $t/b.htpd --force --ocr off -q > /dev/null 2>&1; e=$(date +%s%N)
  same=$(cmp -s <(grep -v "^generated: " $t/a.htpd) <(grep -v "^generated: " $t/b.htpd) && [ -s $t/a.htpd ] && echo same || echo DIFFERENT); echo "$(( (m-s)/1000000 )) $(( (e-m)/1000000 )) $same $d"; rm -rf $t; }
export -f one
for dir in "$@"; do ls -d $dir/*/ | sed 's#/$##'; done | xargs -P 4 -I{} bash -c 'one "{}"'
