"""What a new version writes differently.  what_changed.py OLD NEW DIR...   Test articles: totals only."""
import sys,re,collections,difflib; from pathlib import Path
sys.path.insert(0,'/home/user/htpd/tests/bench'); import articles as ar
TEST={n.split('.')[0] for n,p,_ in ar.listed() if p=='test'}
def lines(p):
    t=p.read_text(encoding='utf-8',errors='replace').split('\n'); return [l for l in t if not re.search(r'generated|timestamp|date:|^\* \d+ signs? w|characters? ha(s|ve) no code|no Unicode mapping|sha256',l)]
tot=collections.Counter(); pair=collections.Counter(); odd=[]; ch=collections.Counter()
for D in sys.argv[3:]:
    for d in sorted(Path(D).iterdir()):
        a,b=d/f'{sys.argv[1]}.htpd',d/f'{sys.argv[2]}.htpd'
        if not a.is_file() or not b.is_file(): continue
        A,B=lines(a),lines(b); tot['files']+=1
        note=re.search(r'(?m)^\* (\d+) signs? w.*?none: (.*)\.$',b.read_text(errors='replace'))
        if A==B:
            tot['same text']+=1; continue
        tot['changed']+=1; test=d.name.split('.')[0] in TEST; tot['changed, test part']+=test
        if test: continue
        for op,i1,i2,j1,j2 in difflib.SequenceMatcher(None,A,B,autojunk=False).get_opcodes():
            if op=='equal': continue
            x,y=A[i1:i2],B[j1:j2]; tot['line blocks']+=1
            if len(x)!=len(y): odd.append((d.parent.name+'/'+d.name,x[:4],y[:4])); tot['blocks with another number of lines']+=1; continue
            for u,v in zip(x,y):
                if u==v: continue
                for o,k1,k2,l1,l2 in difflib.SequenceMatcher(None,u,v,autojunk=False).get_opcodes():
                    if o!='equal': pair[u[k1:k2],v[l1:l2]]+=1
print(dict(tot)); print(len(pair),'different replacements'); 
for (u,v),n in pair.most_common(int(1e9)): 
    if n>=int(6): print(n,repr(u),'→',repr(v),end=' ; ')
print('\n--- blocks with another number of lines:',len(odd))
import json; json.dump([odd,[(u,v,n) for (u,v),n in pair.items()]],open('/tmp/htpd-work/changed.json','w'))
