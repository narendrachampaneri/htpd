"""Runs of 3+ letters/digits side by side in fonts in which signs are read (all articles with signs)"""
import glob,collections,re,json
S='/tmp/htpd-work'; import sys; sys.path.insert(0,'/home/user/htpd/tests/bench'); import articles as ar
T={n.split('.')[0] for n,p,_ in ar.listed() if p=='test'}
runs=collections.Counter(); docs=collections.defaultdict(set)
for fn in glob.glob(S+'/votes/art-*.txt'):
    doc=None; rows={}
    for l in open(fn,encoding='latin-1'):
        l=l.rstrip('\n')
        if l.startswith('DOC '): doc=l[4:]; rows[doc]=[]; continue
        m=re.fullmatch(r'(\d+) (.*) ([0-9a-f]+) (seen|new( .*))',l); rows[doc].append((m[1],m[2],int(m[3],16),(m[5] or '').split()[:1]))
    for doc,rs in rows.items():
        signed={f for _,f,c,s in rs if s and s!=['0']}; clear=set()
        prev=None; run=''
        for p,f,c,s in rs+[(None,None,0,[])]:
            al=0<c<0x80 and chr(c).isalnum()
            if (p,f)==prev and al: run+=chr(c)
            else:
                if len(run)>=3 and prev[1] in signed: runs[run]+=1; docs[run].add(doc)
                run=chr(c) if al else ''
            prev=(p,f)
print([(r,n,len(docs[r])) for r,n in runs.most_common(400) if len(r)<=4][:40])
