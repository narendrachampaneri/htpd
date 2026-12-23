#!/bin/bash
# convert one PDF with the sanitizer build; print a line when it reports something: asan_dir.sh PDF
o=$(mktemp -d /tmp/htpd-work/asan.XXXX); ASAN_OPTIONS=detect_leaks=0 timeout 300 /tmp/htpd-work/src-asan/build/htpd convert "$1" --single -o $o/x.htpd --force -q --ocr off > $o/log 2>&1; e=$?
if grep -q "runtime error\|AddressSanitizer" $o/log; then echo "REPORT $1"; grep -m2 "runtime error\|AddressSanitizer" $o/log; else echo "clean exit $e"; fi; rm -rf "$o"
