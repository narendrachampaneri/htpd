"""Wrong codes that network A reads right by the rules and B does not, by drawing.  cmp_nets.py DATA A B   (needs readnet-A, readnet-B, net-*.pkl)"""
import sys,pickle,collections,subprocess,numpy as np; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import signs_data as d, train_signs as t
S=Path('/tmp/htpd-work'); f,A,B=sys.argv[1:4]; names=d.articles(f); J=[]
for n,(sh,_) in enumerate(pickle.load(open(S/f'data/new-{f}.pkl','rb'))):
    codes=collections.Counter(a for a,_ in {(s.font,s.code) for s in sh})
    J+=[(names[n],s) for s in sh if s.picture is not None and s.code and s.shown and codes[s.font]<20 and not 0xD800<=ord(s.code)<=0xDFFF and t.one(s.code)!=t.one(s.shown)]
def read(g): return [int(l.split()[0],16) for l in subprocess.run([S/f'dbg/readnet-{g}'],input=''.join(f"{ord(s.code):X} {s.picture.tobytes().hex().upper()}\n" for _,s in J),capture_output=True,text=True).stdout.split('\n') if l.strip()]
X=np.array([s.picture for _,s in J]); N={g:pickle.load(open(S/f'data/net-{g}.pkl','rb')) for g in(A,B)}; L={g:N[g].likely(X) for g in N}; r={g:read(g) for g in N}
ok=lambda g,i: r[g][i] and t.one(chr(r[g][i]))==t.one(J[i][1].shown)
for a,b in((A,B),(B,A)):
    rows=collections.defaultdict(list)
    for i,(n,s) in enumerate(J):
        if ok(a,i) and not ok(b,i): rows[s.code+' is '+s.shown].append(i)
    print(f'== {a} right, {b} not: {sum(map(len,rows.values()))}')
    for k,v in sorted(rows.items(),key=lambda z:-len(z[1])):
        i=v[0]; s=J[i][1]; o=[]
        for g in(a,b):
            c,p=N[g].classes,L[g][i]; j=np.argsort(-p)[:2]; o.append(f"{g}: {p[c.index(t.one(s.shown))] if t.one(s.shown) in c else 0:.2f}, claimed {p[c.index(t.one(s.code))] if t.one(s.code) in c else -1:.3f} ({' '.join(f'{c[q] or chr(9633)} {p[q]:.2f}' for q in j)})")
        print(' ',k,len(v),J[i][0],s.font[-14:],' | '.join(o))
