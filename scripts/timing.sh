#!/usr/bin/env bash
# where does default-mode time go: figures or OCR? $1 = pdf
f=$1; H=/home/user/htpd/build/htpd; o=$(mktemp -d)
for opt in "--ocr off --figures off" "--ocr off" "--figures off" ""; do
 s=$(date +%s.%N); timeout 90 $H convert "$f" --single -o $o/x.htpd --force $opt >/dev/null 2>&1; e=$(date +%s.%N)
 printf '%-26s %6.2f s   ' "[${opt:-default}]" "$(echo "$e-$s"|bc)"; done; echo " $f"; rm -r "$o"
