#!/usr/bin/env bash
# runs.sh ID PAGE : the runs found by the new step on one page
D=/tmp/htpd-work/data/pmctrain; [ -d $D/PMC$1.1 ] || D=/tmp/htpd-work/data/pmcmore
grep -q "^PMC$1\." /tmp/htpd-work/tables-work/unseen-ids.txt && { echo "unseen article: not shown"; exit 1; }
F=$(ls -d $D/PMC$1.* | head -1)
TBDBG=1 /tmp/htpd-work/tables-work/tool/dump $F/a.pdf $2 cols 2>/dev/null | grep "^RUN\|^  row\|^MADE\|^   why" | cut -c1-${W:-230}
