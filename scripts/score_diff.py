import json,sys
sys.path.insert(0,"/home/user/htpd/tests/bench"); sys.path.insert(0,"/tmp/htpd-work/scripts")
from pathlib import Path
import run_bench as rb, articles as ar
N=json.load(open('arttime/new.json')); O={}
for s in ('pmctrain','pmc'):
    for k,v in json.load(open(f'arttime/old-{s}.json'))['per'].items(): O[f'{s}/{k}']=v
d=[(n['art_heads_ok']-O[k].get('h_found',0),n['art_heads_false']-O[k].get('h_extra',0),k) for k,n in N.items() if k in O]
print('found: more',sum(x[0] for x in d if x[0]>0),'less',sum(x[0] for x in d if x[0]<0),'| false: more',sum(x[1] for x in d if x[1]>0),'less',sum(x[1] for x in d if x[1]<0))
for a,b,k in sorted(d)[:7]+sorted(d,key=lambda x:-abs(x[1]))[:6]:
    p=Path('data')/k; T=ar.truth((p/'a.xml').read_bytes()); h=rb.parse_htpd(p/'t3b.htpd'); L=ar.letters
    have=[t for _,t in h.contents]; miss=[t for t in T['headings'] if L(t) not in {L(x) for x in have}]
    known={L(t) for t in (*T['titles'],*ar.PRINTED)}
    print(k,a,b,'| missed now but found before:',[t[:60] for t in miss if t not in O[k]['h_missing']][:4],'| false now, not before:',[t[:60] for t in have if L(t) not in known and t not in O[k]['h_extra_list']][:4],'| false before:',[t[:50] for t in O[k]['h_extra_list']][:3])
