#!/bin/bash
# asan_build.sh SOURCE: brings the sanitizer copy up to date with a source tree and builds it
S=/tmp/htpd-work; A=$S/src-asan; for d in src include cli tests model; do mkdir -p $A/$d; (cd $1/$d && tar cf - .) | (cd $A/$d && tar xf - --keep-newer-files 2>/dev/null); done; cp $1/Makefile $A/
cd $A && make -j4 all build/htpd_tests PDFIUM_ROOT=/home/user/htpd/third_party/pdfium OPT="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" LDFLAGS="-fsanitize=address,undefined -L/home/user/htpd/third_party/pdfium/lib -Wl,-rpath,'\$\$ORIGIN'" 2>&1 | grep -E "warning|error" | head; ls -la build/htpd build/htpd_tests | awk '{print $6,$7,$8,$9}'
