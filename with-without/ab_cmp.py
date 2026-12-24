import json,re,sys
sys.path.insert(0,'/tmp/claude-0/s/757132536798/scratchpad/scripts')
from ab_show import load
key=json.load(open('/tmp/claude-0/s/757132536798/scratchpad/ab/key/key.json'))
def answers(r):
    _,res,_=load(r); out={}
    for l in res['result'].split('\n'):
        m=re.match(r'\s*\|?\s*(\d+)\s*\|\s*(.*?)\s*(?:\|\s*([^|]*))?\|?\s*$',l)
        if m: out[int(m[1])]=(m[2],(m[3] or '').strip())
    return out,res['result']
if __name__=='__main__':
    d=sys.argv[1]; runs=sys.argv[2:]; A={r:answers(r) for r in runs}
    for x in key[d]:
        print(f"\n[{x['n']}] ({x['kind']}) {x['question'][:150]}\n    KEY  {str(x['answer'])[:260]}  | p. {x['pages']}")
        for r in runs:
            a=A[r][0].get(x['n']); print(f"    {r[-2:]}   {a[0][:330]}  | p. {a[1]}" if a else f"    {r[-2:]}   -- no line --")
