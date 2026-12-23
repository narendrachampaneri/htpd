# flyer.py OUT.pdf FONT.ttf HEADING... : a normal page: the heading in the font, text in Helvetica
import sys
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen.canvas import Canvas
out, font, *heads = sys.argv[1:]
pdfmetrics.registerFont(TTFont('Head', font))
page = Canvas(out, pagesize=(595, 842))
for h in heads:
    page.setFont('Head', 28); page.drawString(72, 740, h)
    page.setFont('Helvetica', 11)
    for k in range(6):
        page.drawString(72, 700 - 14 * k, 'We bake every morning from seven, with flour from the mill in the valley, line %d.' % k)
    page.showPage()
page.save()
