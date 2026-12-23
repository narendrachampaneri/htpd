"""Symbols that carry meaning: how many of the publisher's survive in the output. Look-alikes count as right."""
import os, re, json, subprocess, collections, sys, unicodedata
from concurrent.futures import ThreadPoolExecutor
D="/tmp/htpd-work/data/pmc"; FN=sys.argv[1] if len(sys.argv)>1 else "fast.htpd"
EQ={"°":"°º˚∘⁰ᵒ○◦","μ":"μµ","±":"±","≥":"≥⩾≧","≤":"≤⩽≦","×":"×✕⨯✖","−":"−–‐-—","α":"αɑ","β":"βß","→":"→"}
def visible(x):
    s=x.find("<body"); e=x.find("</body>"); b=x[s:e]
    b=re.sub(r"<tex-math.*?</tex-math>|<mml:math.*?</mml:math>|<ref-list.*?</ref-list>"," ",b,flags=re.S)
    import html; return html.unescape(re.sub(r"<[^>]+>"," ",b))
def one(d):
    if json.load(open(f"{D}/{d}/a.json")).get("is_historical_ocr") or not os.path.exists(f"{D}/{d}/{FN}"): return None
    x=visible(open(f"{D}/{d}/a.xml",encoding="utf-8").read()); t=open(f"{D}/{d}/{FN}",encoding="utf-8").read().split("\n# Figures")[0]
    p=subprocess.run(["pdftotext","-layout",f"{D}/{d}/a.pdf","-"],capture_output=True).stdout.decode("utf-8","replace")
    ctrl=len(re.findall(r"[\x01-\x08\x0b\x0e-\x1f]",p)); pua=len(re.findall(r"[\ue000-\uf8ff]",p))
    r={}
    for s,al in EQ.items():
        if s in "−→": continue
        a=sum(x.count(c) for c in al if not(s=="°" and c in "⁰ᵒ○◦"))
        if a>=5: r[s]=(a,sum(t.count(c) for c in al),sum(p.count(c) for c in al))
    return d,r,ctrl,pua,t.count("\ufffd")
with ThreadPoolExecutor(4) as ex: R=[r for r in ex.map(one,sorted(os.listdir(D))) if r]
print(len(R),"docs"); worst=[]; tot=collections.Counter(); docs=set()
for d,r,ctrl,pua,fffd in R:
    for s,(a,b,p) in r.items():
        tot[s,"xml"]+=a; tot[s,"out"]+=min(a,b)
        if b<a*.4: worst.append((d,s,a,b,p,ctrl,pua,fffd)); docs.add(d)
print("symbol survival:",{s:f"{tot[s,'out']}/{tot[s,'xml']}" for s in EQ if tot[s,'xml']})
print("docs where a meaningful symbol is mostly gone:",len(docs),"of",len(R))
print("doc              sym xml out pdftotext | control-chars private-use U+FFFD")
for w in sorted(worst,key=lambda w:-w[2]): print("  %-14s %s %4d %3d %4d | %4d %4d %4d"%w)
