#!/usr/bin/env bash
# convert.sh BINARY OUTNAME IDLIST DIR : converts DIR/<id>/a.pdf for each id of IDLIST into OUT/<OUTNAME>/<id>.htpd, 2 at a time
export BIN=$1 NAME=$2 DIR=$4 OUT=/tmp/htpd-work/tables-work/out/$2; LIST=$3
mkdir -p "$OUT"
one() { timeout 200 "$BIN" convert "$DIR/$1/a.pdf" --single -o "$OUT/$1.htpd" --force --ocr off --figures off -q > "$OUT/$1.log" 2>&1; echo "$?"; }
export -f one
xargs -P 2 -I{} bash -c 'one "{}"' < "$LIST" | sort | uniq -c
