import sys; sys.path.insert(0,'/home/user/htpd/tests/data')
from reportlab.pdfgen import canvas; from reportlab.lib.pagesizes import letter
from reportlab.lib.utils import ImageReader; from PIL import Image, ImageDraw
W,H=letter
im=Image.new('RGB',(400,300),'white'); d=ImageDraw.Draw(im); d.rectangle((5,5,394,294),outline='black',width=6)
for i in range(8): d.line((20+i*48,280,60+i*48,40+i*20),fill='red' if i<4 else 'blue',width=6)
c=canvas.Canvas(sys.argv[1],pagesize=(H,W),pageCompression=1)
c.setPageRotation(90)
c.saveState(); c.translate(W,0); c.rotate(90)      # now x runs along the long side: 792 wide, 612 high
c.setFont('Helvetica',10)
for i in range(12): c.drawString(60,520-13*i,'The curves on the right show the load of the charger over one day, line %d.'%i)
c.drawImage(ImageReader(im),500,200,240,180); c.drawString(500,185,'Figure 1: Load of the charger over one day')
c.restoreState(); c.showPage(); c.save()
