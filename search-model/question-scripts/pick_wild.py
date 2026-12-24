"""Source B, step 1: picks PDFs of CC-MAIN-2021-31-PDF-UNTRUNCATED at random (fixed seed) from its tables: English, 6-300 pages, with text, no form, no scan, at most 2 per web site."""
import csv, gzip, random, re, json, sys
from pathlib import Path
csv.field_size_limit(10**9)
Q=Path('/tmp/claude-0/s/757132536798/scratchpad/qa'); M=Q/'dl/ccmeta'; SEED='htpd-qa-wild-1'
def rows(name):
    with gzip.open(M/name,'rt',encoding='utf-8-sig',errors='replace',newline='') as f:
        yield from csv.DictReader(f)
SCAN=re.compile(r'scan|capture|abbyy|\bocr\b|canon|xerox|ricoh|konica|minolta|kyocera|digital sending|twain|image conversion|omnipage|paperport|readiris|toshiba|sharp |lexmark|kofax|djvu|internet archive|luradocument|hp officejet|fujitsu|epson|brother|cvision|cvista|pfu',re.I)
ok={}; n=0
for r in rows('tika-20230714.csv.gz'):
    n+=1
    try:
        if r['tika_eval_lang']!='eng' or r['parse_status']!='OK' or r['encrypted']=='t' or r['has_xfa']=='t' or r['pdf_has_acroform_fields']=='t' or r['container_exception']: continue
        p=int(r['num_pages'] or 0); t=int(r['tika_eval_num_alpha_tokens'] or 0); oov=float(r['tika_eval_oov'] or 1); um=float(r['pdf_overall_unmapped_unicode_chars'] or 0)
    except ValueError: continue
    if not 6<=p<=300 or t<1800 or t/p<90 or oov>0.55 or um>0.05: continue
    if SCAN.search(r['xmp_creator_tool']+' '+r['pdf_producer']): continue
    ok[r['file_name']]=(p,t,round(oov,3))
print('rows',n,'after the text table',len(ok),flush=True)
for r in rows('pdfinfo-20230315.csv.gz'):
    f=r['file_name']
    if f in ok and (r['form'] not in ('none','') or SCAN.search((r['creator'] or '')+' '+(r['producer'] or ''))): del ok[f]
print('after the info table',len(ok),flush=True)
names=sorted(ok); random.Random(SEED).shuffle(names); names=names[:6000]; host={}
want=set(names)
for r in rows('cc-hosts-20230303.csv.gz'):
    if r['file_name'] in want: host[r['file_name']]=r['host']
def site(h):
    a=h.lower().split('.'); k=3 if len(a)>=3 and len(a[-1])==2 and a[-2] in ('co','com','org','gov','ac','edu','net','gob','or','go','govt','sch','nsw','vic','qld','wa','sa') else 2
    return '.'.join(a[-k:])
with open(Q/'dl/wild_order.jsonl','w',encoding='utf-8') as g:
    for i,f in enumerate(names):
        if f in host: g.write(json.dumps(dict(order=i,file=f,host=host[f],site=site(host[f]),pages=ok[f][0],tokens=ok[f][1],oov=ok[f][2]))+'\n')
print('written',len(host))
