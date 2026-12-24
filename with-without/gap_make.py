# Gap questions: a sentence from the publisher's file with one value taken out. The value holds a sign (±, ×, µ, °, ≤ ...).
import sys,re,json,random,unicodedata
sys.path.insert(0,'/home/user/htpd/tests/bench'); import articles as a
F='/home/user/htpd/build/articles/test/'; names=json.load(open('/tmp/claude-0/s/757132536798/scratchpad/ab/key/signs_articles.json')); rnd=random.Random(20261224); out={}
V=re.compile(r'(?<![\w.,])(?:[≤≥]\s?\d[\d.,]*\d?%?|\d[\d.,]*\s?±\s?\d[\d.,]*\d?%?|\d[\d.,]*\s?[×]\s?(?:g|\d[\d.,]*)|\d[\d.,]*\s?°\s?C?|\d[\d.,]*\s?[μµ][A-Za-z]{1,2}(?:/\w+)?|[αβγκΔ]\s?=\s?−?\d[\d.]*)(?![\w])')
for n in names:
    tr=a.truth(open(F+n+'.xml','rb').read()); c=[]
    for p in tr['paragraphs']:
        for m in V.finditer(p):
            l=' '.join(p[:m.start()].split()[-9:]); r=' '.join(p[m.end():].split()[:6])
            if len(l.split())<6 or V.search(l) or p.count(l)>1: continue
            c.append(dict(left=l,right=r,answer=m.group(0).strip(' .,'),where=p[:40]))
    rnd.shuffle(c); seen=set(); q=[]
    for x in c:
        if x['answer'] in seen: continue
        seen.add(x['answer']); q.append(x)
        if len(q)==7: break
    out[n]=q; print(n,len(c),[x['answer'] for x in q])
json.dump(out,open('/tmp/claude-0/s/757132536798/scratchpad/ab/key/gaps.json','w'),indent=1,ensure_ascii=False)
