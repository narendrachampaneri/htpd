#!/usr/bin/env bash
# every test article with figures (no OCR), with both programs; $1 = program, $2 = output name
export BIN=$1 OUTNAME=$2
one() { d=$1; s=$(date +%s%N); timeout 100 $BIN convert "$d/a.pdf" --single -o "$d/$OUTNAME" --force --ocr off > "$d/$OUTNAME.log" 2>&1; echo "$? $(( ($(date +%s%N) - s) / 1000000 )) $d"; }
export -f one
ls -d /tmp/htpd-work/data/pmc/*/ | sed 's#/$##' | xargs -P ${P:-4} -I{} bash -c 'one "{}"'
