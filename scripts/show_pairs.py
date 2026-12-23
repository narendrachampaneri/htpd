"""Pictures of right characters that a network would change: show_pairs.py TAG OUT.png PAIRS('b→β r→η')"""
import sys,pickle,subprocess; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from PIL import Image,ImageDraw,ImageFont; from model import signs_data as d, train_signs as t
S=Path('/tmp/htpd-work'); tag,out=sys.argv[1:3]; want=set(sys.argv[3].split()); hit=[]
for f in('learn','check'):
    names=d.articles(f); q=[(names[n],s) for n,(sh,_) in enumerate(pickle.load(open(S/f'data/new-{f}.pkl','rb'))) for s in sh if s.picture is not None and s.code and any(w[0]==s.code for w in want) and t.one(s.shown)==t.one(s.code)]
    r=subprocess.run([S/f'dbg/readnet-{tag}'],input=''.join(f"{ord(s.code):X} {s.picture.tobytes().hex().upper()}\n" for _,s in q),capture_output=True,text=True).stdout.split('\n')
    hit+=[(n,s,chr(int(l.split()[0],16))) for (n,s),l in zip(q,r) if int(l.split()[0],16) and s.code+'→'+chr(int(l.split()[0],16)) in want]
F=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',15); W=12; hit=hit[:48]; im=Image.new('RGB',(W*130,(len(hit)//W+1)*150),'white'); dr=ImageDraw.Draw(im)
for k,(n,s,g) in enumerate(hit): x,y=k%W*130,k//W*150; dr.text((x+3,y+2),f'{s.code}→{g}',fill='black',font=F); im.paste(Image.fromarray(255-s.picture.reshape(24,24)).resize((96,96)),(x+8,y+24)); dr.text((x+3,y+124),n[:12],fill='#555',font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',10)); dr.text((x+3,y+136),s.font[-18:],fill='#555',font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',10))
im.save(out); print(len(hit),im.size)
