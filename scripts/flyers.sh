#!/bin/bash
# flyers.sh BINARY: converts all flyers; prints the headings that the signs step changed (there should be none)
S=/tmp/htpd-work; O=$S/flyer/out-$$; mkdir -p $O; export O; ls $S/flyer/${FLY:-pdf}/*.pdf | xargs -P 3 -n 40 bash -c 'b=$0; for p in "$@"; do $b convert $p --single -o $O/$(basename $p .pdf).htpd --force --ocr off --figures off -q >/dev/null 2>&1; done' $1
grep -lE 'signs? (was|were) read from' $O/*.htpd | while read f; do echo "$(basename $f .htpd): $(grep -m1 '^title:' $f | cut -c8-)"; done > $S/flyer/last-${FLY:-pdf}.txt; echo "$(ls $O | wc -l) pages, changed: $(wc -l < $S/flyer/last-${FLY:-pdf}.txt), fonts: $(sed 's/-[0-9]*: .*//' $S/flyer/last-${FLY:-pdf}.txt | sort -u | wc -l)"; head -${2:-6} $S/flyer/last-${FLY:-pdf}.txt; rm -rf $O
