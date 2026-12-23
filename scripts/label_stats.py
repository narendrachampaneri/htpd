import pickle,collections,unicodedata
S='/tmp/htpd-work/data/'; R=pickle.load(open(S+''+__import__('sys').argv[1]+'','rb'))
import sys; sys.path.insert(0,S+'../scripts'); from label import parts
agree=dis=0; wrong=collections.Counter(); docs=collections.defaultdict(set); split=0; perlab=collections.defaultdict(set); npic=collections.Counter(); nopic=collections.Counter()
small=collections.Counter()
for name,g,x in R:
    for a,f,c,u,t,p,flag,v in g:
        if p is None: nopic[flag,'labelled' if v else '-']+=1; continue
        if not v: continue
        (top,n),*rest=collections.Counter(v).most_common(); tot=sum(v.values())
        if n<0.8*tot: split+=1; continue
        perlab[top].add(name); npic[top]+=1
        same=parts(c)==parts(top) if 32<=c<0xD800 or 0xF900<=c<0xFFF0 else False
        if same: agree+=1
        else: dis+=1; wrong[(f'{c:X}:{chr(c) if c>32 and not 0xD800<=c<0xF900 else "?"}',top)]+=n; docs[(f'{c:X}:{chr(c) if c>32 and not 0xD800<=c<0xF900 else "?"}',top)].add(name); small['font <20' if u<20 else 'font >=20']+=1
print('pictures whose claim agrees with the publisher',agree,'| differs',dis,'| publisher characters differ among themselves',split,'| without picture',dict(nopic)); print('differing by size of font:',dict(small))
print('differences (code:claimed, publisher) characters/articles:',[f'{a}→{b} {n}/{len(docs[a,b])}' for (a,b),n in sorted(wrong.items(),key=lambda x:-len(docs[x[0]])) if len(docs[a,b])>=2 or n>=8][:130])
print('signs by number of articles:',[f'{c} {len(s)}' for c,s in sorted(perlab.items(),key=lambda x:-len(x[1])) if not c.isascii() or not c.isalnum()][:140])
