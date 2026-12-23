import sys,os,re,subprocess,collections
sys.path.insert(0,"/home/user/htpd/reader"); from pathlib import Path; from htpd_reader import open_bundle
from concurrent.futures import ThreadPoolExecutor
D="/tmp/htpd-work/data/wild"
def one(d):
    try: return _one(d)
    except Exception as e: BAD.append((d,type(e).__name__,str(e)[-90:])); return None
BAD=[]
def _one(d):
    f=Path(f"{D}/{d}/fast.htpd")
    if not f.exists(): return None
    p=subprocess.run(["pdftotext","-layout",f"{D}/{d}/a.pdf","-"],capture_output=True).stdout.decode("utf-8","replace")
    info=subprocess.run(["pdfinfo",f"{D}/{d}/a.pdf"],capture_output=True).stdout.decode("utf-8","replace")
    b=open_bundle(f); pages=b.page_count or 1; W=lambda s: re.findall(r"\w+",s.lower())
    t=" ".join([s.title+" "+s.text for s in b.sections]); a,c=collections.Counter(W(p)),collections.Counter(W(t))
    cov=sum((a&c).values())/max(1,sum(a.values()))
    real=[s for s in b.sections if s.heading_from not in("none","pages") and "Front matter" not in s.title and not re.search(r" - pages? \d",s.title) and not re.match(r"Page \d",s.title)]
    src=collections.Counter(s.heading_from for s in real); prod=(re.search(r"Producer:\s*(.*)",info) or [0,""])[1][:34]
    return d,pages,sum(a.values()),cov,len(real),dict(src),prod,p.count("\ufffd"),sum(1 for ch in p if "\ue000"<=ch<="\uf8ff")
with ThreadPoolExecutor(4) as ex: R=[r for r in ex.map(one,sorted(os.listdir(D))) if r]
print(len(R),"converted;","pages",sum(r[1] for r in R)); T=[r for r in R if r[2]>=100]
print("with a text layer:",len(T)," scans / no text:",len(R)-len(T))
print("words of the text layer kept: median %.3f; docs under 0.95: %d; under 0.9: %d"%(sorted(r[3] for r in T)[len(T)//2],sum(r[3]<.95 for r in T),sum(r[3]<.9 for r in T)))
L=[r for r in T if r[1]>=4]; print("docs of 4+ pages with text:",len(L)," no heading found at all:",sum(r[4]==0 for r in L)," fewer than 1 per 4 pages:",sum(r[4]<r[1]/4 for r in L))
print("lowest coverage:"); [print("   %s p%d words %d kept %.2f heads %d %s"%(r[0],r[1],r[2],r[3],r[4],r[6])) for r in sorted(T,key=lambda r:r[3])[:9]]
print("no headings:"); [print("   %s p%d words %d %s"%(r[0],r[1],r[2],r[6])) for r in L if r[4]==0][:12]
