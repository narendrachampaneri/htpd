"""Cuts every document of the split into passages (nn/passages.py, the same cut for everybody) and keeps them in work/passages/<id>.json."""
import sys, json, re, hashlib, multiprocessing as mp
from pathlib import Path
Q=Path('/tmp/claude-0/s/757132536798/scratchpad/qa'); NN=Path('/tmp/claude-0/s/757132536798/scratchpad/nn'); OUT=Q/'work/passages'; OUT.mkdir(parents=True,exist_ok=True)
sys.path.insert(0,str(NN)); sys.dont_write_bytecode=True
from passages import passages, open_bundle, count_tokens
BIG=re.compile(r'^[\W\d]*(\w[.)]\s+)?(references?( cited)?|bibliograph(y|ies)|literature( cited)?|works cited|(\w+ )?index|gnu (free|general|lesser|affero|library).*licen[sc]e.*)\W*$',re.I)
SMALL=re.compile(r'^[\W\d]*(\w[.)]\s+)?((table of )?contents|list of (figures|tables|acronyms|symbols)|acknowledge?ments?|author contributions?|funding( .*)?|(declaration of )?(conflicts?|competing) (of )?interests?( statement)?|data availability.*|copyright( notice.*)?|licen[sc]es?|legal( notices?)?|trademarks?|key ?words|footnotes|colophon|publisher.s note)\W*$',re.I)
LEAD=re.compile(r'(\. ?){6,}|·{4,}|_{8,}'); CITE=re.compile(r'\bdoi\b|https?://\S+$|\(\d{4}\)[.,;:]|et al\.,? .{0,60}\d{4};|\d+\(\d+\):\s?\d+',re.I); TOC=re.compile(r'^\W*(?:[\dA-Z][\d.]*\s+)?[^.;:!?]{3,90}\s\d{1,4}$')
def by_title(ps):
    """Passages that stand in a list of references, an index, a licence, ...; not used when that would be most of the document (a wrong heading)."""
    n={}
    for p in ps: n[p['sec']]=n.get(p['sec'],0)+p['n']
    big={p['i'] for p in ps if any(BIG.search(x) for x in p['path'].split(' > ')[1:])}
    if sum(p['n'] for p in ps if p['i'] in big)>0.6*sum(p['n'] for p in ps): big=set()
    return big|{p['i'] for p in ps if n[p['sec']]<600 and SMALL.search(p['path'].split(' > ')[-1])}
def junk(p,titled):
    if p['i'] in titled: return 1
    t=p['text']
    if LEAD.search(t): return 1
    w=re.findall(r'[^\W\d_]{2,}',t)
    if len(w)<4: return 2                                  # a label or bare numbers: may stand in a piece, is no source of a question
    if p['kind']!='table' and len(w)<=14 and all(TOC.match(x) for x in t.split('\n')): return 1       # a line of a list of contents
    if len(CITE.findall(t))>=2: return 1
    return 0
def one(i):
    o=OUT/(i+'.json')
    ps=passages(open_bundle(Q/'docs'/(i+'.htpd'))); r=[]
    for p in ps: r.append(dict(i=p['i'],sec=p['sec'],path=p['path'],page=p['page'],head=p['head'],text=p['text'],kind=p['kind'],n=count_tokens(p['text'])))
    titled=by_title(r)
    for p in r: p['junk']=junk(p,titled)
    o.write_text(json.dumps(r,ensure_ascii=False),encoding='utf-8'); return i,len(r),sum(x['n'] for x in r),sum(x['n'] for x in r if x['junk']!=1),hashlib.sha256((Q/'docs'/(i+'.htpd')).read_bytes()).hexdigest()
if __name__=='__main__':
    s=json.load(open(Q/'split.json')); ids=s['blind']+s['train']
    with mp.Pool(2) as pool, open(Q/'work/cut.tsv','w') as g:
        for r in pool.imap_unordered(one,ids,chunksize=4): print(*r,sep='\t',file=g)
    print('documents',len(ids),'passages.py',hashlib.sha256((NN/'passages.py').read_bytes()).hexdigest())
