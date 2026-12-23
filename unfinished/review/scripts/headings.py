# headings.py WORK FONTDIR... : one document per font and heading, with the right codes; counts how many headings the new converter changes
import subprocess, sys, re
from pathlib import Path
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen.canvas import Canvas
work = Path(sys.argv[1]); work.mkdir(exist_ok=True, parents=True)
bin = '/tmp/htpd-work/review-work/binnew/htpd'
heads = ['Contents', 'Introduction', 'Welcome', 'Summer Menu', 'Our Team', 'Thank you!', 'Kick-off meeting', 'Conference 2024', 'Price List', 'MENU', 'Chapter 6', 'Newsletter']
fonts = [f for d in sys.argv[2:] for f in sorted(Path(d).glob('*.ttf'))]
hit, n, bad = 0, 0, {}
for f in fonts:
    try: face = TTFont('H_' + re.sub(r'\W', '_', f.stem), str(f))
    except Exception: continue
    pdfmetrics.registerFont(face)
    for k, h in enumerate(heads):
        if any(not face.face.charToGlyph.get(ord(c)) for c in h if c != ' '): continue
        pdf = work / 'h.pdf'
        p = Canvas(str(pdf), pagesize=(595, 842))
        p.setFont(face.fontName, 26); p.drawString(72, 740, h)
        p.setFont('Helvetica', 11)
        for j in range(5): p.drawString(72, 700 - 14 * j, 'We bake every morning from seven, with flour from the mill in the valley, line %d.' % j)
        p.save()
        r = subprocess.run([bin, 'convert', pdf, '--single', '-o', work / 'h.htpd', '--force', '--ocr', 'off', '--figures', 'off'], capture_output=True, text=True)
        n += 1
        text = (work / 'h.htpd').read_text(encoding='utf-8')
        m = re.search(r'signs? (was|were) read from (.*)', text)
        if m:
            hit += 1
            title = re.search(r'^title: "?(.*?)"?$', text, re.M)
            bad.setdefault(f.stem, []).append(f'{h} -> {title.group(1) if title else "?"}')
print(n, 'documents,', hit, 'changed, in', len(bad), 'of', len(fonts), 'fonts')
for f, b in bad.items(): print(' ', f, '|', '; '.join(b))
