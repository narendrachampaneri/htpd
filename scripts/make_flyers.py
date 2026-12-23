"""One page with a heading in a decorative font, all codes right: make_flyers.py OUTDIR FONT.ttf...   (nothing in it may be changed)"""
import re,sys; from pathlib import Path; from concurrent.futures import ProcessPoolExecutor
from reportlab.pdfbase import pdfmetrics; from reportlab.pdfbase.ttfonts import TTFont; from reportlab.pdfgen.canvas import Canvas
HEADS=['Contents','Introduction','Welcome','Summer Menu','Our Team','Thank you!','Kick-off meeting','Conference 2024','Price List','MENU','Chapter 6','Newsletter','FAQ','Our clients','Tea & cake']
def one(job):
    f,out=job; n=0
    try: face=TTFont('H_'+re.sub(r'\W','_',f.stem),str(f))
    except Exception: return 0
    pdfmetrics.registerFont(face)
    for k,h in enumerate(HEADS):
        if any(not face.face.charToGlyph.get(ord(c)) for c in h if c!=' '): continue
        p=Canvas(str(out/f'{f.stem}-{k:02}.pdf'),pagesize=(595,842)); p.setFont(face.fontName,26); p.drawString(72,740,h); p.setFont('Helvetica',11)
        for j in range(5): p.drawString(72,700-14*j,'We bake every morning from seven, with flour from the mill in the valley, line %d.'%j)
        p.save(); n+=1
    return n
if __name__=='__main__':
    out=Path(sys.argv[1]); out.mkdir(exist_ok=True)
    with ProcessPoolExecutor(3) as ex: print(sum(ex.map(one,[(Path(f),out) for f in sys.argv[2:]])),'pages')
