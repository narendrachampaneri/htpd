"""Rules that decide whether a font is a font of text: flyers (nothing may change) against articles (nothing may be lost)"""
import re,glob,collections,json,sys
S='/tmp/htpd-work'
def load(kind):
    docs={}; doc=None
    for fn in glob.glob(f'{S}/votes/{kind}-*.txt'):
        for l in open(fn,encoding='latin-1'):
            l=l.rstrip('\n')
            if l.startswith('DOC '): doc=docs.setdefault(l[4:],[]); continue
            m=re.fullmatch(r'(\d+) (.*) ([0-9a-f]+) (seen|new( .*))',l); p,font,code=int(m[1]),m[2],int(m[3],16); f=['','','',m[4][:4].strip()]+(m[5] or '').split()
            doc.append((p,font,code,(int(f[4],16),float(f[5]),int(f[6],16),float(f[7]),int(f[8],16),float(f[9]),f[10]=='1') if f[3]=='new' else None))
    return docs
alnum=lambda c:c<0x80 and chr(c).isalnum()
def fonts(doc):
    """(font, page) in order: the readings known by then"""
    seen=collections.defaultdict(dict)   # font -> (code,k) -> reading
    pages=collections.OrderedDict()
    for p,font,code,r in doc:
        if r is not None: seen[font].setdefault(code,[]).append(r)
        pages.setdefault((p,font),collections.Counter())[code]+=1
    return seen,pages
def run(docs,rule):
    lost=0; kept=0; bad=set(); n=0
    for name,doc in docs.items():
        seen,pages=fonts(doc); text=set()
        for (p,font),codes in pages.items():
            rs={c:seen[font].get(c,[]) for c in codes if c}
            clear=any(r[6] for v in rs.values() for r in v)
            if len(codes)>=20 or clear: text.add(font)
            change=sum(n for c,n in codes.items() if c and any(r[0] for r in rs[c]))
            if font in text or not change: continue
            if rule(rs): lost+=change; bad.add((name,font,p))
            else: kept+=change
    return kept,lost,bad
def parts(rs,limit=0.02):
    L={c:v for c,v in rs.items() if alnum(c) and v}
    possible=[c for c,v in L.items() if any(r[1]>limit for r in v)]; changed=[c for c,v in L.items() if any(r[0] for r in v)]
    letterlike=[c for c,v in L.items() if any((r[2] and alnum(r[2]) and r[3]>0.5) or r[1]>limit for r in v)]
    return len(L),len(possible),len(changed),len(letterlike),len(L)-len(changed)
rules={
 'none':lambda rs:False,
 'stay>=3, >changed':lambda rs:(lambda t:t[4]>=3 and t[4]>t[2])(parts(rs)),
 'possible>=3, >changed':lambda rs:(lambda t:t[1]>=3 and t[1]>t[2])(parts(rs)),
 'possible>=2, >changed':lambda rs:(lambda t:t[1]>=2 and t[1]>t[2])(parts(rs)),
 'possible>=1, >changed':lambda rs:(lambda t:t[1]>=1 and t[1]>t[2])(parts(rs)),
 'letterlike>=3, >changed':lambda rs:(lambda t:t[3]>=3 and t[3]>t[2])(parts(rs)),
 'letterlike>=2, >changed':lambda rs:(lambda t:t[3]>=2 and t[3]>t[2])(parts(rs)),
 'possible(0.005)>=3, >changed':lambda rs:(lambda t:t[1]>=3 and t[1]>t[2])(parts(rs,0.005)),
 'possible(0.005)>=2, >changed':lambda rs:(lambda t:t[1]>=2 and t[1]>t[2])(parts(rs,0.005)),
}
if __name__=='__main__':
    fly,art=load('fly'),load('art'); print(len(fly),'flyers',len(art),'articles')
    for n,r in rules.items():
        k,l,b=run(fly,r); k2,l2,b2=run(art,r)
        print(f'{n:32} flyers: still changed {k:4} characters | articles: kept {k2}, lost {l2} in {len({x[0] for x in b2})}')
