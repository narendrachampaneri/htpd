#!/usr/bin/env bash
# builds the dump tool against the library of the worktree: tool/make.sh [NAME]
cd /tmp/htpd-work/wt/tables && g++ -std=c++23 -O1 -Iinclude -isystem third_party/pdfium/include /tmp/htpd-work/tables-work/tool/dump.cpp build/libhtpd_core.a -Lthird_party/pdfium/lib -Wl,-rpath,'$ORIGIN' -lpdfium -pthread -o /tmp/htpd-work/tables-work/tool/${1:-dump} && cp -n build/libpdfium.so /tmp/htpd-work/tables-work/tool/ ; echo built
