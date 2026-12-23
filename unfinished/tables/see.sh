#!/usr/bin/env bash
# see.sh ID PAGE [stage] [from] [count] : the lines of one page of a learning article (short), only lines of the page
D=/tmp/htpd-work/data/pmctrain; [ -d $D/PMC$1.1 ] || D=/tmp/htpd-work/data/pmcmore
grep -q "^PMC$1\." /tmp/htpd-work/tables-work/unseen-ids.txt && { echo "unseen article: not shown"; exit 1; }
F=$(ls -d $D/PMC$1.* | head -1)
/tmp/htpd-work/tables-work/tool/${DUMP:-dump} $F/a.pdf $2 ${3:-cols} 2>/dev/null | cut -c1-${W:-200} | tail -n +${4:-1} | head -${5:-60}
