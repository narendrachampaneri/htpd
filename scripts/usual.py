"""Would a table 'which sign usually stands under this code' help?  usual.py TAG...  (net-TAG.pkl; rules as in signs.cpp, in Python)"""
import sys,re,pickle,collections,numpy as np; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import signs_data as d, train_signs as t
S=Path('/tmp/htpd-work'); src=Path('/home/user/htpd/src/signs.cpp').read_text()
ALIKE=[eval('"'+g.replace('"','\\"') +'"') if False else g.encode().decode('unicode_escape').encode('latin1').decode() if False else g for g in re.findall(r'U"((?:[^"\\]|\\.)*)"',src.split('kAlike[] = {')[1].split('};')[0])]; ALIKE=[g.replace('\\"','"') for g in ALIKE]
KINDS=["-−—","′’'‘´`"]; LAT="abcdefghiklmnpqrstuwxyzDFGLPQSWXY"; GRE="αβχδεφγηικλμνπθρστυωξψζΔΦΓΛΠΘΣΩΞΨ"; SG=t.signs()
def cases(f):
    out=[]
    for n,(sh,_) in enumerate(pickle.load(open(S/f'data/new-{f}.pkl','rb'))):
        codes=collections.Counter(a for a,_ in {(s.font,s.code) for s in sh})
        out+=[(n,s) for s in sh if s.picture is not None and s.code and codes[s.font]<20 and not 0xD800<=ord(s.code)<=0xDFFF]
    return out
D={f:cases(f) for f in('learn','check')}
pairs=collections.defaultdict(set)
for n,s in D['learn']:
    if s.shown and t.one(s.shown)!=t.one(s.code) and t.one(s.shown) in {t.one(c) for c in SG}: pairs[s.code,t.one(s.shown)].add(n)
print('pairs seen in 2+ articles:',' '.join(f'{a}{b}{len(v)}' for (a,b),v in sorted(pairs.items(),key=lambda z:-len(z[1])) if len(v)>=2))
def judge(cl,p,code,usual,low):
    sh=lambda chars: sum(p[cl[c]] for c in set(chars) if c in cl); k=t.one(code)
    if k not in cl: return 0
    said=k+''.join(g for g in ALIKE if k in g)+(k.upper() if 'a'<=k<='z' else '')
    if sh(said)>.02: return 0
    if code in LAT and sh(t.one(GRE[LAT.index(code)]))>=.25: return GRE[LAT.index(code)]
    c=max(((p[cl[c]],c) for c in cl if c in SG),default=(0,''))
    if usual and c[1] in usual.get(code,()) and c[0]>=low: return c[1]
    cert=c[0]
    for g in KINDS:
        if c[1] in g: cert=sh(g)
    return c[1] if c[0]>=.3 and cert>=.8 else 0
for tag in sys.argv[1:]:
    net=pickle.load(open(S/f'data/net-{tag}.pkl','rb')); cl={c:i for i,c in enumerate(net.classes) if c}
    for f,J in D.items():
        P=net.likely(np.array([s.picture for _,s in J])); r=[]
        for low in(None,.6,.5,.4,.3,.25):
            c=collections.Counter(); new=[]
            for (n,s),p in zip(J,P):
                us=None if low is None else {s.code:[b for (a,b),v in pairs.items() if a==s.code and len(v-({n} if f=='learn' else set()))>=2]}
                g=judge(cl,p,s.code,us,low or 0)
                if not s.shown: c['unchecked']+=bool(g); continue
                if t.one(s.code)==t.one(s.shown): c['HARM']+=bool(g); continue
                if t.one(s.shown) not in {t.one(x) for x in SG}: c['WRONG']+=bool(g); continue
                c['right' if g and t.one(g)==t.one(s.shown) else 'WRONG' if g else 'left']+=1
                if g and t.one(g)!=t.one(s.shown): new.append(f'{s.code} is {s.shown} read {g}')
            r.append(f"{low}: right {c['right']} left {c['left']} wrong {c['WRONG']} harm {c['HARM']} unchecked {c['unchecked']} {new[:3]}")
        print(tag,f,'|',' | '.join(r))
