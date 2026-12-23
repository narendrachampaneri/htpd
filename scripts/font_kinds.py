import sys,collections; sys.path.insert(0,'/tmp/htpd-work/scripts')
from fontTools.ttLib import TTFont; from pathlib import Path; from multiprocessing import Pool
W='±×÷·≤≥<>=+−≠≈~≡∞∂∇∫√∈∝→←↑↓°′″†‡*()[]⟨⟩•αβγδζηθικλμνξπρστυφχψωΓΔΘΛΞΠΣΦΨΩ⌈⌉⌊⌋≪≫↔⇒⇔⇐⇌≅≃∧∨∩∪⊂⊆⊃⊇∥⊕⊗⊙∅∀∃¬✓✗▪■□○●▲△▼▽◆★☆…ħℓ♀♂⊥∠∴★⟶—®{}|∼'
def one(p):
    try:
        f=TTFont(p,fontNumber=0,lazy=True); return p.suffix.lower(),('glyf' in f),p.stem,set(map(chr,(f.getBestCmap() or {})))&set(W)
    except Exception as e: return p.suffix.lower(),None,p.stem,set()
if __name__=='__main__':
    ps=[p for p in Path('fonts/all').rglob('*') if p.suffix.lower() in('.ttf','.otf') and p.is_file()]
    with Pool(4) as pool: R=pool.map(one,ps,chunksize=8)
    c={True:collections.Counter(),False:collections.Counter()}; n=collections.Counter()
    for s,g,stem,h in R:
        n[s,g]+=1
        if g is not None:
            for x in h: c[g][x]+=1
    print(dict(n)); print('TrueType outlines / PostScript outlines:'); print(' '.join(f'{x}{c[True][x]}/{c[False][x]}' for x in dict.fromkeys(W)))
