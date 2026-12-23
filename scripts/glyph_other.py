import sys,io,contextlib,pickle,collections
sys.argv=['x']
with contextlib.redirect_stdout(io.StringIO()): import glyph_check as G
D=G.D; te=pickle.load(open(D+'glyphs-test.pkl','rb')); bad=lambda u: u<32 or 127<=u<160 or 0xE000<=u<=0xF8FF or u>=0xFFF0
uses={d:collections.defaultdict(set) for d,_ in te}
for d,g in te:
    for (f,gid,u),im,n in g: uses[d][f].add(u)
A=collections.defaultdict(lambda:[0,0,set(),set()])
for d,f,g,u,b,p,k,pa in G.prop:
    if len(uses[d][f])<20 and b not in G.SYM:
        v=A[('bad code' if bad(u) else chr(u)),b]; v[0]+=k; v[1]=max(v[1],p); v[2].add(d); v[3].add(f)
print('to signs outside the list, small fonts only:'); 
for (a,b),(k,p,ds,fs) in sorted(A.items(),key=lambda t:-t[1][0])[:45]: print(f'   {a!r:>10} -> {b!r}  {k:4d} times  best p {p:.3f}  articles {len(ds)}  fonts {sorted(fs)[:3]}')
m,cls=pickle.load(open(D+'glyph-model.pkl','rb')); print(len(cls),'characters the trial network knows:',''.join(cls))
big=collections.Counter()
for d,f,g,u,b,p,k,pa in G.prop:
    if len(uses[d][f])>=20 and p>=.95 and pa<=.02: big[(chr(u) if not bad(u) else 'bad',b)]+=k
print('in large fonts (would never be touched):',big.most_common(20))
