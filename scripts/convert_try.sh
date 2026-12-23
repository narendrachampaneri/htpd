#!/usr/bin/env bash
# same as convert_all.sh but with the throwaway build; $1 = data dir, $2 = output name
dir=$1; export OUTNAME=$2; export BIN=/tmp/htpd-work/src-try/build/htpd
one() { d=$1; timeout 100 $BIN convert "$d/a.pdf" --single -o "$d/$OUTNAME" --force --ocr off --figures off > "$d/$OUTNAME.log" 2>&1; echo "$? $d"; }
export -f one
ls -d "$dir"/*/ | sed 's#/$##' | xargs -P 4 -I{} bash -c 'one "{}"' | awk '{print $1}' | sort | uniq -c
