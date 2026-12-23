import sys,json,subprocess,numpy as np; from pathlib import Path; from multiprocessing import Pool; from PIL import Image,ImageDraw,ImageFont
S=Path('/tmp/htpd-work'); K=json.load(open(S/'kinds.json'))
docs=sorted({l[0][1] for a,b,l in K}); where={d.name:d for D in ('data/wild','data/pmc','data/pmctrain') for d in (S/D).iterdir()}
def cut(doc):
    out=S/'cg'/(doc+'.cut'); subprocess.run([S/'dbg/cuttext',where[doc]/'a.pdf',out],capture_output=True); r=[]
    for l in open(out,errors='replace'):
        f=l.split()
        if f[0]=='SHAPE' and f[5] not in('none','empty'): r.append((f[2],int(f[3],16),int(f[4]),f[5]))
    out.unlink(); return doc,r
if __name__=='__main__':
    with Pool(4) as p: C=dict(p.map(cut,docs))
    bad=lambda u: u<32 or 127<=u<160 or 0xE000<=u<=0xF8FF or u>=0xFFF0
    # which picture: the network's answer, read by the C++ program
    font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',17); small=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',10)
    W=15; cell=(112,142); im=Image.new('RGB',(W*cell[0],(len(K)//W+1)*cell[1]),'white'); dr=ImageDraw.Draw(im); missing=[]
    for k,(a,b,l) in enumerate(sorted(K,key=lambda x:-sum(n for n,_ in x[2]))):
        x,y=k%W*cell[0],k//W*cell[1]; doc=l[0][1]; cand=[s for s in C[doc] if s[2]<20 and (bad(s[1]) if a=='' else chr(s[1])==a)]
        text=''.join(f"{0 if a=='' else ord(a):X} {s[3]}\n" for s in cand); out=subprocess.run([S/'dbg/readnet'],input=text,capture_output=True,text=True).stdout.split('\n')
        hit=[s for s,o in zip(cand,out) if o.split()[0]==f'{ord(b):X}']
        dr.rectangle((x,y,x+cell[0]-1,y+cell[1]-1),outline='#cccccc'); dr.text((x+4,y+2),f"{a or '∅'} → {b}",fill='black',font=font); dr.text((x+4,y+126),f'{doc[:11]} x{sum(n for n,_ in l)}',fill='#555555',font=small)
        if hit: im.paste(Image.fromarray(255-np.frombuffer(bytes.fromhex(hit[0][3]),np.uint8).reshape(24,24)).resize((96,96)),(x+8,y+27))
        else: missing.append((a,b,doc))
    im.save(S/'sheet-kinds.png'); print(im.size,'no picture for',missing)
