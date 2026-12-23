#!/bin/bash
f=$1; o=$2/$(basename "$f" .pdf); /tmp/htpd-work/src-gap/build/htpd convert "$f" --single -o $o.htpd --force -q --figures off --ocr off 2>&1 >/dev/null | grep -a "^SPACE" | sed "s|\$|\t$(basename "$f" .pdf)|" > $o.txt; rm -f $o.htpd
