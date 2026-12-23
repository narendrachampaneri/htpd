"""Judge a network with the rules of the converter.  judge_net.py NET.cpp TAG DATA...   (NET.cpp: as src/signs_net.cpp)"""
import sys,subprocess,pickle,collections,os; from pathlib import Path
sys.path.insert(0,'/home/user/htpd'); from model import signs_data as d, train_signs as t
S=Path('/tmp/htpd-work'); H='/home/user/htpd'; net,tag,data=sys.argv[1],sys.argv[2],sys.argv[3:]
exe=S/f'dbg/readnet-{tag}'; subprocess.run(['g++','-std=c++23','-O2',*([f'-I{S}/ext/include'] if os.environ.get('EXT') else []),f'-I{H}/include',f'-I{H}/src',str(S/'dbg/readnet.cpp'),f'{H}/src/signs.cpp',net,'-o',str(exe)],check=True)
one=t.one; can={one(c) for c in t.signs()}|set('{}⌈⌉⌊⌋≪≫∥∧∨∩∪⊂⊃⊆⊇⊕⊗∅∀∃⊥↔⇒⇔' if os.environ.get('EXT') else '')
for f in data:
    R=pickle.load(open(S/f'data/new-{f}.pkl','rb')); jobs=[]
    for n,(shapes,_) in enumerate(R):
        codes=collections.Counter(a for a,_ in {(s.font,s.code) for s in shapes})
        jobs+=[(n,s) for s in shapes if s.picture is not None and (not s.code or codes[s.font]<20) and not(0xD800<=ord(s.code or 'a')<=0xDFFF)]
    text=''.join(f"{ord(s.code) if s.code else 0:X} {s.picture.tobytes().hex().upper()}\n" for _,s in jobs)
    out=subprocess.run([str(exe)],input=text,capture_output=True,text=True).stdout.split('\n'); names=d.articles(f) if f in('learn','check') else None
    c=collections.Counter(); bad=[]; un=collections.Counter(); left=collections.Counter(); docs=collections.defaultdict(set)
    for (n,s),o in zip(jobs,out):
        g=int(o.split()[0],16); sign=chr(g) if g else ''
        if not s.shown:
            if sign: un[(s.code or '∅')+'→'+sign]+=1; docs[(s.code or '∅')+'→'+sign].add(n); c['unchecked','changed']+=1
            continue
        k='no code' if not s.code else 'right code' if one(s.code)==one(s.shown) else 'wrong code'
        if k!='right code' and one(s.shown) not in can: k+=', no sign'
        r='left' if not sign else 'right sign' if one(sign)==one(s.shown) else 'WRONG SIGN'; c[k,r]+=1
        if r=='WRONG SIGN': bad.append(f"{names[n] if names else n} {s.font[-18:]} {s.code or '∅'} is {s.shown} read {sign}")
        if r=='left' and k in('no code','wrong code'): left[f"{s.code or '∅'} is {s.shown}"]+=1
    print(f'== {tag} on {f}: '+' | '.join(f'{a}: {b} {n}' for (a,b),n in sorted(c.items()))); print('   WRONG:',bad[:25]); print('   left:',left.most_common(25)); print('   unchecked:',[(k,n,len(docs[k])) for k,n in un.most_common(int(os.environ.get('MANY',45)))])
