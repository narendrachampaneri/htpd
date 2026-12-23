import sys,pickle,collections,re; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path
S=Path('/tmp/htpd-work')
for f in ('learn','check'):
    R=pickle.load(open(S/f'data/new-{f}.pkl','rb')); c=collections.Counter(); lab=collections.defaultdict(collections.Counter); docs=collections.defaultdict(set); pics=collections.defaultdict(set)
    for n,(shapes,_) in enumerate(R):
        for s in shapes:
            if s.code: continue
            face=s.font.split('+')[-1]; c[face,'whole' if s.picture is not None else 'none']+=1; docs[face].add(n)
            if s.shown: lab[face][s.shown]+=1
            if s.picture is not None and not s.shown: pics[face].add(s.picture.tobytes())
    faces=sorted({a for a,_ in c},key=lambda a:-c[a,'whole']); print('==',f,len(faces),'fonts with lost codes;',sum(v for (a,k),v in c.items() if k=='whole'),'whole',sum(v for (a,k),v in c.items() if k=='none'),'none')
    for a in faces[:45]: print(f"{a[:28]} {c[a,'whole']}/{c[a,'none']} docs {len(docs[a])} shapes unnamed {len(pics[a])} {''.join(x for x,_ in lab[a].most_common(8))}",end=' ; ')
    print(); print('EX fonts:',[(a,c[a,'whole'],c[a,'none'],len(docs[a]),len(pics[a])) for a in faces if re.search('EX|Ext|ext',a)])
