"""Lost codes that are visible and not read as a sign: how many, in which articles, what they are.  unsure.py NET T OUT.png"""
import sys,collections,numpy as np; sys.path.insert(0,'/tmp/htpd-work/scripts'); from net import *; from net_check import net_of
from PIL import Image,ImageDraw,ImageFont
net=net_of(sys.argv[1]); T=float(sys.argv[2]); per=collections.Counter(); kinds=collections.Counter(); K={}; tot=collections.Counter(); done=collections.Counter()
for data in ('learn.pkl','proof.pkl'):
    for name,g,_ in load(data):
        g=[q for q in g if q[5] is not None and bad(q[2]) and not 0xE000<=q[2]<=0xF8FF and not (q[2]==2 and any(x in '-‐­' for x in q[7]))]
        if not g: continue
        P=net.predict(np.array([q[5] for q in g],np.float32)/255)
        for q,p in zip(g,P):
            i=int(p.argmax()); s=net.classes[i] or 'other'; tot['articles',name]=1
            if s in SIGNS and p[i]>=T: done['characters']+=q[4]; done['pictures']+=1; continue
            per[name]+=q[4]; k=('U+%X'%q[2],q[1].split('+')[-1][-16:],s if p[i]>=.5 else '?'); kinds[k]+=q[4]; K.setdefault(k,(q,p[i],s))
print('articles with lost codes',len(tot),'| read as a sign',dict(done),'| not sure',sum(per.values()),'characters in',len(per),'articles; most:',per.most_common(12)); print(kinds.most_common(70))
F=ImageFont.truetype('/tmp/htpd-work/fonts/all/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',11); L=[k for k,_ in kinds.most_common(120)]; cols=12; W,H=106,100; im=Image.new('L',(cols*W,((len(L)+cols-1)//cols)*H),255); d=ImageDraw.Draw(im)
for i,k in enumerate(L):
    q,p,s=K[k]; X,Y=i%cols*W,i//cols*H; im.paste(Image.fromarray(255-q[5].reshape(24,24)).resize((72,72),0),(X+2,Y+27)); d.text((X+3,Y+1),f'{k[0]} x{kinds[k]}',font=F,fill=0); d.text((X+3,Y+13),f'{k[1][-9:]} {s} {p:.2f}',font=F,fill=90); d.rectangle((X,Y,X+W-1,Y+H-1),outline=200)
im.save(sys.argv[3])
