#!/usr/bin/env bash
# convert every <dir>/<id>/a.pdf: convert_with.sh BINARY OUTNAME DIR... (4 at a time, no OCR, no figures: text and structure only)
export BIN=$1 OUTNAME=${2%.htpd}.htpd; shift 2
one() { d=$1; timeout 200 $BIN convert "$d/a.pdf" --single -o "$d/$OUTNAME" --force --ocr off --figures off --keep-headers -q > "$d/$OUTNAME.log" 2>&1; echo "$? $d"; }
export -f one
for dir in "$@"; do ls -d "$dir"/*/ | sed 's#/$##'; done | xargs -P 4 -I{} bash -c 'one "{}"' | awk '{print $1}' | sort | uniq -c
