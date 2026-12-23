"""Harder: headings with gaps between the letters, and a page whose text starts with one large letter: make_flyers2.py spaced|initial OUTDIR FONT.ttf..."""
import re,sys; from pathlib import Path; from concurrent.futures import ProcessPoolExecutor
from reportlab.pdfbase import pdfmetrics; from reportlab.pdfbase.ttfonts import TTFont; from reportlab.pdfgen.canvas import Canvas
def one(job):
    kind,f,out=job; n=0
    try: face=TTFont('H_'+re.sub(r'\W','_',f.stem),str(f))
    except Exception: return 0
    pdfmetrics.registerFont(face)
    for k,h in enumerate(['Contents','Welcome','Our Team','Price List','MENU','Newsletter'] if kind=='spaced' else 'ABCDEFGHIKLMNOPQRSTUVWY123456789'):
        if any(not face.face.charToGlyph.get(ord(c)) for c in h if c!=' '): continue
        p=Canvas(str(out/f'{f.stem}-{k:02}.pdf'),pagesize=(595,842))
        if kind=='spaced': p.setFont(face.fontName,26); p.drawString(72,740,h,charSpace=14)
        else: p.setFont(face.fontName,42); p.drawString(72,686,h)
        p.setFont('Helvetica',11)
        for j in range(5): p.drawString(72 if kind=='spaced' or j>1 else 112,700-14*j,'We bake every morning from seven, with flour from the mill in the valley, line %d.'%j)
        p.save(); n+=1
    return n
if __name__=='__main__':
    kind,out=sys.argv[1],Path(sys.argv[2]); out.mkdir(exist_ok=True,parents=True)
    with ProcessPoolExecutor(3) as ex: print(kind,sum(ex.map(one,[(kind,Path(f),out) for f in sys.argv[3:]])),'pages')
