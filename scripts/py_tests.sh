#!/bin/bash
# all Python tests of the project (or of the folder $1), three parts at the same time
cd ${1:-/home/user/htpd}; for d in reader/tests eval/tests model/tests; do (PYTHONPATH=reader:. /tmp/htpd-work/venv/bin/python -m unittest discover -s $d -t . 2>&1 | grep -E "^(Ran|OK|FAILED|ERROR|FAIL)" | tr '\n' ' ' | sed "s#^#$d: #"; echo) & done; wait
