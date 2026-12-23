#!/bin/bash
# final_checks.sh NAME [BINARY]: all 546 PDFs with a converter -> NAME.htpd; the 427 articles with known text scored; compared with sgold (before the signs)
S=/tmp/htpd-work; N=$1; B=${2:-/home/user/htpd/build/htpd}; D="$S/data/wild $S/data/pmc $S/data/pmctrain"; t0=$(date +%s)
cp $B $S/bin/htpd-$N; bash $S/scripts/convert_with.sh $S/bin/htpd-$N $N $D
[ -s $S/chk/score-sgold.json ] || python3 $S/scripts/new_score.py sgold.htpd $S/chk/score-sgold.json
python3 $S/scripts/new_score.py $N.htpd $S/chk/score-$N.json
python3 - $N <<'P'
import json,sys,collections; S='/tmp/htpd-work/chk/'; A,B=json.load(open(S+'score-sgold.json')),json.load(open(S+f'score-{sys.argv[1]}.json'))
for k in sorted({x for v in A.values() for x in v}):
    b=[n for n in A if B[n].get(k,0)>A[n].get(k,0)]; w=[n for n in A if B[n].get(k,0)<A[n].get(k,0)]
    if b or w: print(f'{k:20} more in {len(b):3} articles, less in {len(w):3}',[n for n in (w if 'false' not in k and 'extra' not in k else b) if n.startswith('pmctrain')][:4])
P
echo "$(( $(date +%s)-t0 )) s"
