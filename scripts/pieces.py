import collections; from fontTools.ttLib import TTFont; from fontTools.pens.boundsPen import BoundsPen; from pathlib import Path; from multiprocessing import Pool
R=[(0x239B,0x23AE,'pieces of brackets'),(0x23B7,0x23BD,'root and lines'),(0x2500,0x257F,'box'),(0x2580,0x259F,'blocks'),(0x1D400,0x1D7FF,'math letters'),(0x2E80,0x2FFF,'cjk')]
def one(p):
    try:
        f=TTFont(p,lazy=True); m=f.getBestCmap() or {}
        if 'glyf' not in f: return None
        g=f.getGlyphSet(); u=f['head'].unitsPerEm; fit=collections.Counter()
        for a,b,n in R:
            for c in range(a,b+1):
                if c in m:
                    pen=BoundsPen(g); g[m[c]].draw(pen); q=pen.bounds
                    if q and q[0]/u>-.17 and q[2]/u<1.17 and q[1]/u>-.37 and q[3]/u<.97: fit[n]+=1
                    fit[n+' all']+=1
        return p.stem,fit
    except Exception as e: return None
if __name__=='__main__':
    with Pool(2) as p: r=[x for x in p.map(one,sorted(Path('fonts/all').rglob('*.ttf')),chunksize=8) if x]
    t=collections.Counter(); 
    for s,c in r:
        for k,v in c.items(): t[k]+=v; t[k,'fonts']+=1
    print(t); print([(s,dict(c)) for s,c in r if c['pieces of brackets']][:40])
