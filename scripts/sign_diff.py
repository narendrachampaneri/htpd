"""signs of two conversions against the article.  sign_diff.py DIR OLD NEW"""
import sys,collections,re; from pathlib import Path
sys.path.insert(0,'/home/user/htpd/tests/bench'); import articles as ar
def body(p):
    t=Path(p).read_text(encoding='utf-8',errors='replace'); return t[t.find('\n# '):] if '\n# ' in t else t
tot=collections.defaultdict(collections.Counter); rows=[]
for d in sorted(Path(sys.argv[1]).iterdir()):
    try: xml=ar.signs(ar.text_of(ar.ElementTree.fromstring((d/'a.xml').read_bytes()),{'tex-math'}))
    except Exception: continue
    f=[d/f'{v}.htpd' for v in sys.argv[2:4]]
    if not all(x.is_file() for x in f): continue
    o,n=(ar.signs(re.sub(r'(?m)^\* \d+ signs? w.*$','',body(x))) for x in f)
    tot['truth']+=xml; tot['old found']+=xml&o; tot['new found']+=xml&n; tot['old extra']+=o-xml; tot['new extra']+=n-xml; tot['new missing']+=xml-n
    e=(n-xml)-(o-xml)
    if e: rows.append((sum(e.values()),d.name,dict(e),'missing now:',dict(xml-n)))
for k,c in tot.items(): print(k,sum(c.values()),c.most_common(16))
for r in sorted(rows,reverse=True,key=lambda r:r[0])[:26]: print(*r)
