#!/bin/bash
# runlist.sh BIN OUTDIR LISTFILE
bin=$1; out=$2; mkdir -p $out
while read n; do
  f=/tmp/htpd-work/data/signs/$n.pdf
  [ -f $f ] || continue
  /usr/bin/env python3 - "$bin" "$f" "$out/$n.htpd" >> $out/times.txt <<'PY'
import resource, subprocess, sys, time
b, f, o = sys.argv[1:]
t = time.time()
try: r = subprocess.run([b, 'convert', f, '--single', '-o', o, '--force', '--ocr', 'off', '--figures', 'off'], capture_output=True, timeout=120).returncode
except subprocess.TimeoutExpired: r = 'timeout'
u = resource.getrusage(resource.RUSAGE_CHILDREN)
print(f.split('/')[-1], r, round(time.time() - t, 3), u.ru_maxrss // 1024, round(u.ru_utime + u.ru_stime, 3), flush=True)
PY
done < $3
