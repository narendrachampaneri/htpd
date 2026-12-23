"""A sheet of the pictures of changes that the publisher's text cannot confirm.  sheet_signs.py NET DATA OUT.png T1 T2 [claims|lost]"""
import sys,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of; from rules import cases
from PIL import Image,ImageDraw,ImageFont
net=net_of(sys.argv[1]); T1,T2=float(sys.argv[4]),float(sys.argv[5]); kind=sys.argv[6]=='lost'
C=[x for x in cases(net,load(sys.argv[2])) if x[5]==kind and x[6] and x[3]>=T1 and x[4]<=T2 and x[9] is None]
seen=set(); K=[]
for x in sorted(C,key=lambda x:(x[2],x[1][1])):
    k=(x[1][1].split('+')[-1],x[1][2],x[2])
    if k in seen: continue
    seen.add(k); K.append(x)
print(len(C),'changes,',len(K),'different (font, code, sign)')
F=ImageFont.truetype('/tmp/htpd-work/fonts/all/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',11); big=ImageFont.truetype('/tmp/htpd-work/fonts/all/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',34)
n=int(sys.argv[7]) if len(sys.argv)>7 else 90; K=K[:n]; cols=10; W,H=128,112; im=Image.new('L',(cols*W,((len(K)+cols-1)//cols)*H),255); d=ImageDraw.Draw(im)
for i,x in enumerate(K):
    X,Y=i%cols*W,i//cols*H; im.paste(Image.fromarray(255-x[1][5].reshape(24,24)).resize((72,72),0),(X+2,Y+26)); d.text((X+82,Y+34),x[2],font=big,fill=0)
    c=x[1][2]; d.text((X+3,Y+1),f"{'U+%X'%c if kind else chr(c)} {x[3]:.2f} x{x[1][4]}",font=F,fill=0); d.text((X+3,Y+13),x[1][1][-17:],font=F,fill=90); d.rectangle((X,Y,X+W-1,Y+H-1),outline=200)
im.save(sys.argv[3])
