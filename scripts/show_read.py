"""Pictures that a network reads as a sign: show_read.py READNET-TAG DATA OUT.png SIGNS [code]   (unchecked ones and wrong ones)"""
import sys,pickle,subprocess,collections,numpy as np; from pathlib import Path; from PIL import Image,ImageDraw,ImageFont
sys.path.insert(0,'/home/user/htpd'); from model import signs_data as d, train_signs as t
S=Path('/tmp/htpd-work'); tag,data,out,want=sys.argv[1:5]; code=sys.argv[5] if len(sys.argv)>5 else None
R=pickle.load(open(S/f'data/new-{data}.pkl','rb')); names=d.articles(data); jobs=[]
for n,(shapes,_) in enumerate(R):
    codes=collections.Counter(a for a,_ in {(s.font,s.code) for s in shapes}); jobs+=[(n,s) for s in shapes if s.picture is not None and (not s.code or codes[s.font]<20) and not(0xD800<=ord(s.code or 'a')<=0xDFFF)]
text=''.join(f"{ord(s.code) if s.code else 0:X} {s.picture.tobytes().hex().upper()}\n" for _,s in jobs); o=subprocess.run([str(S/f'dbg/readnet-{tag}')],input=text,capture_output=True,text=True).stdout.split('\n')
hit=[]; per=collections.Counter()
for (n,s),l in zip(jobs,o):
    g=int(l.split()[0],16); sign=chr(g) if g else ''
    if sign and (want=='all' or sign in want) and (code is None or s.code==('' if code=='none' else code)) and (not s.shown or t.one(s.shown)!=t.one(sign)):
        k=(n,s.font,s.code,sign); per[k]+=1
        if per[k]<=2: hit.append((names[n],s,sign))
f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',15); g=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',9); W=15; hit=hit[:180]; im=Image.new('RGB',(W*112,(len(hit)//W+1)*138),'white'); dr=ImageDraw.Draw(im)
for k,(n,s,sign) in enumerate(hit):
    x,y=k%W*112,k//W*138; dr.rectangle((x,y,x+111,y+137),outline='#ccc'); dr.text((x+3,y+2),f"{s.code or '∅'}→{sign} {'('+s.shown+')' if s.shown else ''}",fill='black',font=f); im.paste(Image.fromarray(255-s.picture.reshape(24,24)).resize((96,96)),(x+8,y+24)); dr.text((x+3,y+122),n[:12]+' '+s.font[-8:],fill='#555',font=g)
im.save(out); print(len(hit),im.size,per.most_common(6))
