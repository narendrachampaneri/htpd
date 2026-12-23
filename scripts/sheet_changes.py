"""A sheet with one picture per kind of change (claim -> sign), from the notes of the new files and the cut pictures."""
import sys,re,collections,subprocess,json; from pathlib import Path
from multiprocessing import Pool
sys.path.insert(0,'/tmp/htpd-work/scripts'); sys.path.insert(0,'/home/user/htpd/tests/bench'); import articles as ar
S=Path('/tmp/htpd-work'); TEST={n.split('.')[0] for n,p,_ in ar.listed() if p=='test'}
def one(d):
    t=(d/'sgnew.htpd').read_text(errors='replace'); m=re.search(r'(?m)^\* \d+ signs? w.*?none: (.*)\.$',t)
    if not m: return []
    s=m.group(1); out=[]; wrong,_,without=s.partition('without a code ')
    for a,b,n in re.findall(r'(`+ ?.+? ?`+) as `(.)` \((\d+)\)',wrong): out.append((d.name,a.strip('` ') or '`',b,int(n)))
    for b,n in re.findall(r'`(.)` \((\d+)\)',without): out.append((d.name,'',b,int(n)))
    return out
dirs=[d for D in ('data/wild','data/pmc','data/pmctrain') for d in sorted((S/D).iterdir()) if (d/'sgnew.htpd').is_file() and d.name.split('.')[0] not in TEST]
R=[x for d in dirs for x in one(d)]; kinds=collections.defaultdict(list)
for doc,a,b,n in R: kinds[a,b].append((n,doc))
print(len(R),'changes of a kind in a document;',len(kinds),'kinds')
for (a,b),l in sorted(kinds.items(),key=lambda kv:-sum(n for n,_ in kv[1])): print(f"{a or 'none'}→{b} {sum(n for n,_ in l)} in {len(l)}",end=' ; ')
json.dump([(a,b,sorted(l,reverse=True)) for (a,b),l in kinds.items()],open(S/'kinds.json','w'))
