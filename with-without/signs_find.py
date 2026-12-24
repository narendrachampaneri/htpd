# In which test articles does the plain text of the PDF hold wrong or lost signs, compared with the publisher's file?
import sys,glob,os,re,json,unicodedata
sys.path.insert(0,'/home/user/htpd/tests/bench')
import articles as a
T='/tmp/claude-0/s/757132536798/scratchpad/ab/tab2/'; F='/home/user/htpd/build/articles/test/'; os.makedirs(T,exist_ok=True)
import subprocess
names=[os.path.basename(x)[:-4] for x in sorted(glob.glob(F+'*.xml'))]
code='''
import pypdfium2 as p,sys
for n in sys.argv[3:]:
    d=p.PdfDocument(sys.argv[1]+n+'.pdf'); s=[x.get_textpage().get_text_range() for x in d]
    open(sys.argv[2]+n+'.app.txt','w',encoding='utf-8',newline='').write('\\n'.join(t if t.endswith('\\n') else t+'\\n' for t in s))
'''
subprocess.run(['/tmp/claude-0/s/757132536798/scratchpad/venv/bin/python','-I','-c',code,F,T,*names],check=True)
SG='±−≤≥×µμαβγδκλσχωΔ°→√∞≈'
def nz(s): s=unicodedata.normalize('NFKC',s); return re.sub(r'\s','',re.sub(r'[−–—‐‑]','−',s)).replace('µ','μ')
rows=[]
for n in names:
    xml=open(F+n+'.xml','rb').read(); tr=a.truth(xml); app=nz(open(T+n+'.app.txt',encoding='utf-8').read())
    lost={}; tot=0
    words=set()
    for p in tr['paragraphs']+[c for t in tr['tables'] for r in t for c in r]:
        for w in re.findall(r'\S*\d\S*\s?[±≤≥×μ°]\s?\S*\d?\S*|[≤≥<>αβγκΔ]\s?=?\s?\d\S*',p):
            words.add(nz(w).strip('.,;()[]'))
    miss=[w for w in words if len(w)>3 and w not in app]
    rows.append((n,len(words),len(miss),sorted(miss)[:4]))
bad=[r for r in rows if r[1]>=5 and r[2]/r[1]>.5]
print('articles',len(rows),'with 5 or more such values',sum(r[1]>=5 for r in rows),'more than half of them not in the plain PDF text:',len(bad))
for r in bad: print(r)
json.dump([r[0] for r in bad],open('/tmp/claude-0/s/757132536798/scratchpad/ab/key/signs_articles.json','w'))
