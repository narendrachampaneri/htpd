import sys,re,glob,collections,unicodedata,statistics as st
sys.path.insert(0,'/home/user/htpd/tests/bench'); import articles as ar
n=lambda s: unicodedata.normalize('NFKC',s)
ACC=set('´`ˆ¨˜ˇ¸˘˚¯˝˛˙')|{chr(c) for c in range(0x300,0x370)}
rows=[]
for f in sorted(glob.glob('/tmp/htpd-work/gaps-art/*.txt')):
    L=[l.rstrip('\n').split('\t') for l in open(f,encoding='utf-8')]
    if not L: continue
    x=L[0][-1]; low=re.sub(r'\s+',' ',n(' '.join(ar.ElementTree.fromstring(open(f'/home/user/htpd/build/articles/dev/{x}.xml','rb').read()).itertext()))).lower()
    for l in L:
        a,b=n(l[6]).lower(),n(l[7]).lower()
        pat=r'\s*'.join(map(re.escape,a))+r'(\s*)'+r'\s*'.join(map(re.escape,b)); m=[bool(k) for k in re.findall(pat,low)]
        kind='open' if not m else 'space' if all(m) else 'none' if not any(m) else 'both'
        if l[6][-1:] in ACC or l[7][:1] in ACC: kind='accent' if kind=='open' else kind+' accent'
        rows.append((kind,float(l[1]),float(l[2]),float(l[3]),float(l[4]),float(l[5]),l[6],l[7],x))
if __name__=='__main__':
    for k in sorted({r[0] for r in rows}):
        g=sorted(r[1] for r in rows if r[0]==k); bx=sorted(r[2] for r in rows if r[0]==k)
        q=lambda v,p: v[min(len(v)-1,int(p*len(v)))]
        print(f'{k:14s} {len(g):5d}  pen gap: min {g[0]:.3f} 1% {q(g,.01):.3f} 5% {q(g,.05):.3f} median {q(g,.5):.3f} 95% {q(g,.95):.3f} max {g[-1]:.3f}   box gap: min {bx[0]:.3f} 5% {q(bx,.05):.3f} median {q(bx,.5):.3f} max {bx[-1]:.3f}')
    print('open, by article:'); by=collections.defaultdict(list)
    for r in rows:
        if r[0]=='open': by[r[8]].append(r)
    for x,L in sorted(by.items(),key=lambda t:-len(t[1])): print('  ',x,len(L),'pen gap',' '.join(f'{r[1]:.2f}' for r in sorted(L,key=lambda r:r[1])[:14]))
    H=[0]*30
    for lo in [i/50 for i in range(0,25)]:
        c=collections.Counter(r[0] for r in rows if lo<=r[1]<lo+.02)
        if c: print(f'  pen gap {lo:.2f}..{lo+.02:.2f}',dict(c))
