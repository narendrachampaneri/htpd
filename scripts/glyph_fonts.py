import sys,io,contextlib,pickle,collections,statistics as st
sys.argv=['x']
with contextlib.redirect_stdout(io.StringIO()): import glyph_check as G
D=G.D; te=pickle.load(open(D+'glyphs-test.pkl','rb')); bad=lambda u: u<32 or 127<=u<160 or 0xE000<=u<=0xF8FF or u>=0xFFF0
uses={d:collections.defaultdict(set) for d,_ in te}
for d,g in te:
    for (f,gid,u),im,n in g: uses[d][f].add(u)
right={(r[1],r[2],r[3]) for r in G.rows if r[0]=='RIGHT'}; fa={(r[1],r[2],r[3]) for r in G.rows if r[0]!='RIGHT'}
for name,S_ in (('right',right),('false alarm',fa)):
    L=[]
    for d,f,g,u,b,p,k,pa in G.prop:
        if (d,repr(chr(u)),b) in S_ and p>=.95: L.append((len(uses[d][f]),d,f,chr(u) if not bad(u) else hex(u),b,round(p,3),k))
    print(name,len(L),'different characters used from that font: ',sorted(x[0] for x in L)); [print('    ',x) for x in sorted(L,reverse=True)[:14]]
for N in (10,15,20,25,30,40):
    c=[sum(len(s) for f,s in uses[d].items() if len(s)<N) for d in uses]; print(f'fonts with fewer than {N} characters: glyphs to look at per article: median {st.median(c)}, mean {st.mean(c):.0f}, max {max(c)}')
c=[sum(1 for f,s in uses[d].items() for u in s if bad(u)) for d in uses]; print('glyphs without a valid code per article: mean',round(st.mean(c),1),'max',max(c),'articles with any',sum(x>0 for x in c),'of',len(c))
