# fontsheet.py OUTDIR FONT.ttf... : prints each character of the font (right codes) into one PDF per font
import sys
from pathlib import Path
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen.canvas import Canvas
out = Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
for f in map(Path, sys.argv[2:]):
    try:
        face = TTFont(f.stem, str(f))
    except Exception as e:
        print(f.stem, 'cannot', e); continue
    chars = [c for c in sorted(face.face.charToGlyph) if c > 0x20 and c != 0xA0 and c != 0xAD and c < 0xFFFF and face.face.charToGlyph[c]]
    pdfmetrics.registerFont(face)
    page = Canvas(str(out / (f.stem + '.pdf')), pagesize=(900, 80 + (len(chars) // 20 + 1) * 40))
    page.setFont(f.stem, 20)
    for i, c in enumerate(chars):
        page.drawString(30 + i % 20 * 42, 40 + i // 20 * 40, chr(c))
    page.save()
