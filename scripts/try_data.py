import sys,time,pickle; sys.path.insert(0,'/home/user/htpd'); from pathlib import Path; from model import signs_data as d
S=Path('/tmp/htpd-work'); t=time.time()
if sys.argv[1]=='fonts': R=d.read_fonts(S/'fonts/all',S/'data/signs-fonts'); print(sum(bool(r) for r in R),'fonts of',len(R),sum(len(r) for r in R),'shapes',sum(s.picture is not None for r in R for s in r),'pictures')
else: R=d.read_articles(sys.argv[1],S/'data/signs'); print(len(R),'articles',sum(len(r) for r,_ in R),'shapes',sum(s.picture is not None for r,_ in R for s in r),'pictures',sum(bool(s.shown) for r,_ in R for s in r),'named')
pickle.dump(R,open(S/f'data/new-{sys.argv[1]}.pkl','wb')); print(round(time.time()-t),'s')
