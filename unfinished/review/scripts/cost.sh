#!/bin/bash
# cost.sh PDF : time and memory of the old and the new converter (memory limited to 6 GB)
ulimit -v 9000000
for b in /tmp/htpd-work/head-src/build/htpd /tmp/htpd-work/review-work/binnew/htpd; do
python3 - $b $1 <<'PY'
import resource, subprocess, sys, time
t = time.time()
try:
    r = subprocess.run([sys.argv[1], 'convert', sys.argv[2], '--single', '-o', '/tmp/htpd-work/review-work/t/cost.htpd', '--force', '--ocr', 'off', '--figures', 'off'], capture_output=True, timeout=150)
    c, e = r.returncode, r.stderr[-200:]
except subprocess.TimeoutExpired: c, e = 'TIMEOUT', b''
u = resource.getrusage(resource.RUSAGE_CHILDREN)
print('  ', 'old' if 'head-src' in sys.argv[1] else 'new', 'exit', c, 'seconds', round(time.time() - t, 2), 'MB', u.ru_maxrss // 1024, e)
PY
done
