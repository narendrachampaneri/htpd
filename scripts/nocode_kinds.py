import sys,collections,glob,re
rows=[]
for fn in glob.glob('/tmp/htpd-work/nocode/*.txt'):
    for l in open(fn,encoding='latin-1'):
        m=re.fullmatch(r'(\S+) NOCODE ([0-9a-f]+) (.*?) ?([0-9a-f]+) ([0-9a-f]+) ([\d.]+) (\d)\n?',l); rows.append(m.groups())
print(len(rows))
def kind(c): c=int(c,16); return 'none' if c in(0,0xfffd) or c<32 or 0x7f<=c<0xa0 else 'F020-F0FF' if 0xf020<=c<=0xf0ff else 'F6xx-F8xx' if c>=0xf600 else 'other private'
t=collections.Counter(); docs=collections.defaultdict(set); f=collections.defaultdict(collections.Counter); conf=collections.defaultdict(list)
for d,c,font,sign,best,p,text in rows:
    k=kind(c),'written' if sign!='0' else ('left' if text=='0' else 'left, font of text'); t[k]+=1; docs[k].add(d); f[k][font.split('+')[-1][:22]]+=1
    if sign!='0': conf[kind(c)].append((float(p),d,font.split('+')[-1],c,chr(int(sign,16))))
for k in sorted(t): print(k,t[k],'in',len(docs[k]),'articles;',dict(f[k].most_common(7)))
for k,v in conf.items(): low=[x for x in v if x[0]<.8]; print(k,'written below 0.8:',len(low),'of',len(v),collections.Counter((x[2],x[4]) for x in low).most_common(8))
