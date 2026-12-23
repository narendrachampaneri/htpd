#!/usr/bin/env bash
# runsall.sh ID : the runs found by the new step in a whole article (pages that differ)
D=/tmp/htpd-work/data/pmctrain; [ -d $D/PMC$1.1 ] || D=/tmp/htpd-work/data/pmcmore
grep -q "^PMC$1\." /tmp/htpd-work/tables-work/unseen-ids.txt && { echo "unseen article: not shown"; exit 1; }
F=$(ls -d $D/PMC$1.* | head -1)
TBDBG=1 /tmp/htpd-work/tables-work/tool/dump $F/a.pdf 0 cols 2>/dev/null | grep "^RUN\|^  row\|^MADE\|^   why" | cut -c1-${W:-230}
