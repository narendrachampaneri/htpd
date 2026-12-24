import json,sys,glob,os
T='/tmp/claude-0/s/757132536798/scratchpad/ab/log/'
def load(r):
    calls={}; res=None; tools=[]
    for l in open(T+r+'.jsonl',encoding='utf-8'):
        try: d=json.loads(l)
        except ValueError: continue
        if d.get('type')=='assistant':
            m=d['message']; calls[m['id']]=m['usage']
            for b in m['content']:
                if b['type']=='tool_use': tools.append((b['name'],json.dumps(b['input'],ensure_ascii=False)))
        if d.get('type')=='result': res=d
    return calls,res,tools
if __name__=='__main__':
    for r in sys.argv[1:]:
        calls,res,tools=load(r)
        if not res: print(r,'no result',open(T+r+'.err').read()[:300]); continue
        u=res['usage']; size=[c.get('input_tokens',0)+c.get('cache_creation_input_tokens',0)+c.get('cache_read_input_tokens',0) for c in calls.values()]
        print(f"{r:12} {res['duration_ms']/1000:6.1f} s (Claude {res['duration_api_ms']/1000:.1f}) steps {len(calls):2} tools {len(tools):3} | new {u['input_tokens']+u['cache_creation_input_tokens']:7} cached {u['cache_read_input_tokens']:8} out {u['output_tokens']:6} | chat size first {size[0]:7} last {size[-1]:7} | ${res['total_cost_usd']:.3f} {res.get('subtype')}")
