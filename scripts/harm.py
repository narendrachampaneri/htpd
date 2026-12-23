"""Right characters that the rules would change, if there were no protection of fonts of text.  harm.py READNET-TAG [show]
(judge_net.py builds dbg/readnet-TAG)"""
import sys,pickle,subprocess,collections; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import train_signs as t
S=Path('/tmp/htpd-work'); tag=sys.argv[1]
def run(q):
    k=max(1,len(q)//2+1); ps=[]
    for i in range(0,len(q),k):
        f=S/f'nb/harm-{tag}-{i}.txt'; f.write_text(''.join(f"{ord(s.code):X} {s.picture.tobytes().hex().upper()}\n" for s in q[i:i+k])); ps.append(subprocess.Popen([S/f'dbg/readnet-{tag}'],stdin=open(f),stdout=subprocess.PIPE,text=True))
    return [int(l.split()[0],16) for p in ps for l in p.communicate()[0].split('\n') if l.strip()]
F=pickle.load(open(S/'data/new-fonts.pkl','rb')); q=[s for sh in F for s in sh if s.picture is not None and s.code]
R=run(q); c=collections.defaultdict(list)
for s,r in zip(q,R):
    if r and t.one(chr(r))!=t.one(s.code): c[s.code+'→'+chr(r)].append(s.font.split('+')[-1])
print(f'fonts: {len(q)} right characters, {sum(map(len,c.values()))} would be changed:',[(k,len(v),sorted(set(v))[:2]) for k,v in sorted(c.items(),key=lambda z:-len(z[1]))[:70]])
for f in('learn','check'):
    q=[s for sh,_ in pickle.load(open(S/f'data/new-{f}.pkl','rb')) for s in sh if s.picture is not None and s.code and s.shown and t.one(s.shown)==t.one(s.code) and not 0xD800<=ord(s.code)<=0xDFFF]
    seen={}; 
    for s in q: seen.setdefault((s.code,s.picture.tobytes()),s)
    q=list(seen.values()); R=run(q); c=collections.defaultdict(list)
    for s,r in zip(q,R):
        if r and t.one(chr(r))!=t.one(s.code): c[s.code+'→'+chr(r)].append(s.font.split('+')[-1])
    print(f'{f}: {len(q)} different right characters, {sum(map(len,c.values()))} would be changed:',[(k,len(v),sorted(set(v))[:2]) for k,v in sorted(c.items(),key=lambda z:-len(z[1]))[:30]])
