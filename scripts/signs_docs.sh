#!/bin/bash
# signs_docs.sh BINARY OUTNAME [JOBS]: converts only the articles in which the program at cd807e5 (hid3) read signs from their shape; then a table: what is written less or more
S=/tmp/htpd-work; cd $S/data; export BIN=$1 OUT=$2
[ -s $S/signs_docs.txt ] || grep -lE '^\* .*signs? (was|were) read from|no code|no Unicode' {wild,pmc,pmctrain}/*/hid3.htpd 2>/dev/null | xargs -n1 dirname > $S/signs_docs.txt
xargs -P ${3:-3} -I{} bash -c 'timeout 200 $BIN convert {}/a.pdf --single -o {}/$OUT.htpd --force --ocr off --figures off -q > {}/$OUT.log 2>&1' < $S/signs_docs.txt
python3 - $OUT <<'P'
import sys,re,collections; from pathlib import Path
S=Path('/tmp/htpd-work'); docs=S.joinpath('signs_docs.txt').read_text().split(); c=collections.Counter(); less=[]; more=[]
def signs(p):
    m=re.findall(r'(?m)^\* (\d+) signs? (?:was|were) read from.*$',p.read_text(errors='replace')); return sum(map(int,m))
sys.path.insert(0,'/home/user/htpd/tests/bench'); import articles as ar
T={n.split('.')[0] for n,p,_ in ar.listed() if p=='test'}
for d in docs:
    a,b=signs(S/'data'/d/'hid3.htpd'),signs(S/'data'/d/f'{sys.argv[1]}.htpd'); c['before']+=a; c['now']+=b; c['documents']+=1; c['changed']+=a!=b
    if a!=b: (less if b<a else more).append((d if d.split('/')[1].split('.')[0] not in T else '(test)',a,b))
print(dict(c)); print('less:',less[:12]); print('more:',more[:12])
P
