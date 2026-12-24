"""Last check of both question files against the documents themselves (cut again with nn/passages.py). Prints counts only."""
import sys; from common import *; sys.path.append('/tmp/claude-0/s/757132536798/scratchpad/nn'); from passages import passages, open_bundle
S=split(); bad=collections.Counter(); fields={'doc','q','style','sec','p','a','answerable','a2','near'}
for part in ('train','blind'):
    by=collections.defaultdict(list); n=0; seen=set()
    for l in open(Q/f'{part}.jsonl',encoding='utf-8'): d=json.loads(l); by[d['doc']].append(d); n+=1
    for i,ds in by.items():
        if i not in S[part]: bad[part,'document of the other side']+=len(ds)
        ps=passages(open_bundle(Q/'docs'/(i+'.htpd'))); keep=passages_of(i)
        if [(p['sec'],p['head'],p['text']) for p in ps]!=[(p['sec'],p['head'],p['text']) for p in keep]: bad[part,'passages differ from the stored cut']+=1
        for d in ds:
            t=' '.join(plain_words(d['q'])); bad[part,'duplicate']+=t in seen; seen.add(t); bad[part,'unknown field']+=bool(set(d)-fields); bad[part,'style']+=d['style'] not in STYLES
            if d['answerable']:
                bad[part,'no passage or no answer']+=not d['p'] or not d['a']
                bad[part,'passage number']+=any(not 0<=x<len(ps) for x in d['p']); bad[part,'section ids']+=d['sec']!=list(dict.fromkeys(ps[x]['sec'] for x in d['p']))
                tx=[norm(full(ps[x])) for x in d['p']]; bad[part,'answer words not in the passages (norm)']+=not any(norm(d['a']) in x for x in tx); bad[part,'answer words not in the first passage']+=d['style']!='two-part' and norm(d['a']) not in tx[0]
                bad[part,'answer longer than 25 words']+=len(d['a'].split())>25; bad[part,'too short']+=len(d['q'].split())<(2 if d['style']=='keywords' else 3)
            else: bad[part,'no-answer question with passages']+=bool(d['p'] or d['a'] or d['sec'])
    print(part,n,'questions,',len(by),'documents'); bad[part,'']+=0
print('faults:',{f'{a}: {b}':k for (a,b),k in bad.items() if k} or 'none')
