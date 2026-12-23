"""Prints the signs, the letters and some other characters in many free fonts, one PDF per font.  font_pdf.py OUTDIR"""
import sys,os,re,random,collections,unicodedata; sys.path.insert(0,'/tmp/htpd-work/scripts')
import pymupdf; from net import SIGNS
from pathlib import Path
out=Path(sys.argv[1]); out.mkdir(exist_ok=True); r=random.Random(5)
SIGN=sorted(SIGNS)+list('−–—ϕϵϑϖ∼∗∘∣‖∥⊥∆∑∏µ')
PLAIN=[chr(c) for c in range(33,127)]
OTHER=list('ÀÁÂÃÄÅÆÇÈÉÊËÌÍÎÏÐÑÒÓÔÕÖØÙÚÛÜÝÞßàáâãäåæçèéêëìíîïðñòóôõöøùúûüýþÿāăąćčďđēęěğĩīįıłńňŏőœřśşšţťũūůűŵŷźżž¡¢£¤¥¦§¨©ª«¬®¯²³´¶¸¹»¼½¾¿€™ﬁﬂ‰ℓℏℜℑℵ⇒⇐⇔↔↦⊂⊃⊆⊇∪∩∧∨∀∃⊕⊗⊙∅∉∴∠∣≪≫≅≃≲≳∓⋯⋮□■▲△▼▽◆◇○★☆✓✗♀♂♦♣♠♥БГДЖЗИЙЛПФЦЧШЩЪЫЬЭЮЯбвгджзийлмнптфцчшщъыьэюя')
fams=collections.defaultdict(list)
for p in sorted(Path('/tmp/htpd-work/fonts/all').rglob('*')):
    if p.suffix.lower() in('.ttf','.otf') and p.is_file() and p.stat().st_size>3000: fams[re.split(r'[-_ ]|(?<=[a-z])(?=[A-Z])',p.stem)[0]+'|'+p.parent.name].append(p)
done=0
for fam,ps in sorted(fams.items()):
    r.shuffle(ps); used=0
    for p in ps:
        if used>=8: break
        try:
            f=pymupdf.Font(fontfile=str(p)); has=lambda c: f.has_glyph(ord(c))
            s=[c for c in SIGN if has(c)]
            if len(s)<25: continue
            chars=s+[c for c in PLAIN if has(c)]+[c for c in OTHER if has(c)]
            doc=pymupdf.open(); page=doc.new_page(width=700,height=900); tw=pymupdf.TextWriter(page.rect)
            for i,c in enumerate(chars): tw.append((30+(i%20)*32,40+(i//20)*36),c,font=f,fontsize=20)
            tw.write_text(page); doc.save(out/(re.sub(r'[^A-Za-z0-9]','_',p.stem)+'.pdf'),garbage=3,deflate=True); used+=1; done+=1
        except Exception as e: print('skipped',p.name,repr(e)[:80])
print(done,'fonts of',len(fams),'families')
