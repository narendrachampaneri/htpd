"""Raw answers -> checked questions: work/<part>_checked.jsonl and the reasons for what was thrown away. For BLIND it prints counts only."""
import sys; from common import *
def dup_key(q): return ' '.join(plain_words(q))
def collect(part):
    raw=[json.loads(l) for l in open(W/f'{part}_raw.jsonl',encoding='utf-8')]; why=collections.Counter(); out=[]; seen={}; sets=collections.defaultdict(list); errs=collections.Counter(); seenraw=set(); npiece=0
    for r in raw:
        if r['err']: errs[r['err'][:40]]+=1; continue
        if (r['doc'],r['k']) in seenraw: continue
        seenraw.add((r['doc'],r['k'])); npiece+=1
        ps=passages_of(r['doc']); allowed=set(r['ids']); lines,bad=json_lines(r['text']); why['no valid JSON']+=bad; why['all lines']+=len(lines)+bad
        for d in lines:
            c,x=check(d,ps,allowed)
            if not c: why[x]+=1; continue
            k=dup_key(c['q']); s=frozenset(content(c['q']))
            if k in seen: why['duplicate']+=1; continue
            if any(len(s&o)/max(1,len(s|o))>=0.8 for o in sets[r['doc']]): why['duplicate']+=1; continue
            seen[k]=1; sets[r['doc']].append(s)
            c.update(doc=r['doc'],k=r['k']); out.append(c)
    with open(W/f'{part}_checked.jsonl','w',encoding='utf-8') as g:
        for c in out: g.write(json.dumps(c,ensure_ascii=False)+'\n')
    return out,why,errs,npiece
if __name__=='__main__':
    part=sys.argv[1]; out,why,errs,n=collect(part); a=[c for c in out if c['answerable']]; u=[c for c in out if not c['answerable']]
    print('pieces',n,'errors',dict(errs)); print('kept: answerable',len(a),'unanswerable',len(u),'of',why.pop('all lines'),'lines'); print('styles',{k:round(v/len(a),3) for k,v in collections.Counter(c['style'] for c in a).items()}); print('sources',collections.Counter(c['doc'][0] for c in a)); print('thrown away:'); [print(f'  {v:5} {k}') for k,v in why.most_common()]
    e=[c['share'] for c in a if c['style']=='everyday']; print('share of the words of an everyday question that stand in the passage: mean',round(sum(e)/max(1,len(e)),2)); print('spent',round(spent(),3))
