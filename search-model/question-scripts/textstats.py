"""Numbers about an .htpd file, for the filters: pages, sections, words, share of English function words, marks of a form."""
import re, collections
EN=set("the of and to in a is for that with as on be are by this it from or an at not which can you your was were have has will if but they we more all one their also other when may use used these its than been into there no any only such do each should must between about some then so our would how what out up".split())
OTHER={'de':set("der die und den das mit für ist nicht auf eine von dem werden sich des bei oder wird ein".split()),'fr':set("le la les des et est une dans pour que qui sur par pas au aux avec sont ce vous".split()),'es':set("el los las una para con por del que se como más su al en y es son".split()),'pt':set("os uma para com não dos das que em por mais ao são ou da do e".split()),'it':set("il che per una con del della sono gli nel non alla dei le di è".split()),'nl':set("het een van en dat niet zijn voor met ook aan bij wordt worden".split())}
def body(path):
    t=path.read_text(encoding='utf-8',errors='replace'); k=t.find('\n<!-- htpd section'); return t,(t[k:] if k>=0 else t)
def stats(path):
    t,b=body(path); m=re.search(r'^pages: (\d+)',t,re.M); s=re.search(r'^sections: (\d+)',t,re.M); ti=re.search(r'^title: "(.*)"\s*$',t,re.M); h=re.search(r'^headings_from: (\S+)',t,re.M)
    plain=re.sub(r'<!--.*?-->',' ',b,flags=re.S); w=re.findall(r"[^\W\d_]+(?:'[^\W\d_]+)?",plain.lower()); c=collections.Counter(w); n=max(1,len(w))
    en=sum(c[x] for x in EN)/n; ot={k:round(sum(c[x] for x in v-EN)/n,3) for k,v in OTHER.items()}; o=max(ot.values())
    lines=[l for l in plain.split('\n') if l.strip()]
    blanks=len(re.findall(r'_{4,}|\.{12,}(?!\s*\d)|☐|□|\[ \]',plain)); short=sum(1 for x in w if len(x)==1)/n
    odd=len(re.findall(r'[\ufffd\ue000-\uf8ff]',plain))/max(1,len(plain))
    return dict(pages=int(m.group(1)) if m else 0,sections=int(s.group(1)) if s else 0,title=ti.group(1) if ti else '',headings=h.group(1) if h else '',words=len(w),english=round(en,3),other=o,blanks=blanks,single=round(short,3),odd=round(odd,5),bytes=len(b))
