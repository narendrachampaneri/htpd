"""The scores of the teacher in the form of model/search/label.py: every line holds the texts."""
import json,glob,pickle,sys; N='/tmp/claude-0/s/757132536798/scratchpad/nn/'; docs={}; n=0; seen=set()
with open(sys.argv[1],'w') as out:
    for f in sorted(glob.glob(N+'lab/*.jsonl')):
        for l in open(f):
            e=json.loads(l); k=(e['doc'],e.get('m',0))
            if (e['doc'],e['q']) in seen: continue
            seen.add((e['doc'],e['q']))
            if k not in docs: docs[k]=pickle.load(open(N+('cache_m/' if k[1] else 'cache/')+e['doc']+'.htpd.pkl','rb'))['t']
            out.write(json.dumps(dict(doc=e['doc'],q=e['q'],style=e.get('style'),answerable=e['ok'],right=e['g'] if e['ok'] else 0,texts=[docs[k][i] for i in e['c']],scores=e['s']),ensure_ascii=False)+'\n'); n+=1
print(n,'questions',len(docs),'documents and cuts')
