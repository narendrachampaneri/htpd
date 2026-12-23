#!/usr/bin/env bash
# try several broken versions of one source file at the same time, each in its own copy: mutants.sh FILE CASES
# CASES: lines "name<TAB>old text<TAB>new text"; prints how many checks fail for each
S=/tmp/htpd-work; F=$1; C=$2; R=$S/${MUTDIR:-mut}; rm -rf $R; mkdir -p $R
one() { IFS=$'\t' read -r name old new < <(sed -n "${1}p" "$C"); d=$R/$(echo "$name" | tr -c 'a-zA-Z0-9\n' _); mkdir -p $d/build
  (cd /tmp/htpd-work/wt/tables && cp -r include src cli tests scripts Makefile $d/ && cp -r build/obj $d/build/ 2>/dev/null; cp build/libpdfium.so build/libhtpd_core.a $d/build/ 2>/dev/null)
  python3 - "$d/$F" "$old" "$new" <<'P' || { echo "$name: TEXT NOT FOUND"; return; }
import sys
p,a,b=sys.argv[1:4]; s=open(p,encoding='utf-8').read()
if s.count(a)!=1: sys.exit(1)
open(p,'w',encoding='utf-8').write(s.replace(a,b))
P
  echo "$name: $(cd $d && mkdir -p tmp && TMPDIR=$d/tmp make test PDFIUM_ROOT=/home/user/htpd/third_party/pdfium 2>&1 | grep -E 'tests,|error:' | head -2 | tr '\n' ' ')"; rm -rf $d; }
export -f one; export S F R C
seq 1 $(grep -c . "$C") | xargs -P ${JOBS:-4} -I{} bash -c 'one {}'
