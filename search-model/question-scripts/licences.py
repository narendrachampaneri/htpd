"""qa/manuals.tsv: for every accepted manual of source A its package or URL, file, SHA-256 and the licence as far as the copyright file of the package says it."""
import json, re, collections, urllib.request
from pathlib import Path
Q=Path('/tmp/claude-0/s/757132536798/scratchpad/qa'); S=json.load(open(Q/'split.json')); part={i:'BLIND' for i in S['blind']}|{i:'TRAIN' for i in S['train']}
NAMES=[('GFDL',r'Free Documentation Licen[sc]e'),('AGPL',r'Affero General Public Licen[sc]e'),('LGPL',r'(Lesser|Library) General Public Licen[sc]e'),('GPL',r'(?<!Affero )(?<!Lesser )(?<!Library )(GNU )?General Public Licen[sc]e|\bGPL ?v?[23]\b|GNU GPL'),('Apache-2.0',r'Apache Licen[sc]e'),('CC',r'Creative Commons[^\n]{0,60}'),('BSD',r'Redistribution and use in source and binary forms|BSD[- ]style|BSD licen[sc]e'),('MIT',r'Permission is hereby granted, free of charge|MIT licen[sc]e|X11 licen[sc]e'),('LPPL',r'LaTeX Project Public Licen[sc]e'),('Artistic',r'Artistic Licen[sc]e'),('MPL',r'Mozilla Public Licen[sc]e'),('public domain',r'public[- ]domain')]
def paras(t):
    for p in re.split(r'\n\s*\n',t):
        d={}; k=None
        for l in p.split('\n'):
            m=re.match(r'^([A-Za-z][\w-]*):\s*(.*)$',l)
            if m: k=m.group(1).lower(); d[k]=m.group(2)
            elif k and l[:1] in ' \t': d[k]+='\n'+l.strip()
        yield d
def match(pats,name):
    for g in pats.split():
        if re.fullmatch(re.escape(g).replace(r'\*','.*').replace(r'\?','.'),name): return len(g.replace('*',''))
    return -1
def licence(t):
    if re.search(r'^Format:',t,re.M):
        main=''; doc=[]; al=collections.Counter()
        for d in paras(t):
            if 'license' in d and d['license']: al[d['license'].split('\n')[0].strip()]+=1
            if 'files' in d and 'license' in d:
                l=d['license'].split('\n')[0].strip()
                if '*' in d['files'].split(): main=l
                if re.search(r'(^|[/\s])(docs?|manual|documentation|Doc|man|help|guide)[/*\s]|\.(texi|texinfo|tex|pdf|xml|rst)\b',d['files']): doc.append(l)
            elif 'license' in d and not main and 'files' not in d and not al: main=d['license'].split('\n')[0].strip()
        doc=[x for x in dict.fromkeys(doc) if x and x!=main]; r='package: '+(main or '(not stated for all files)')
        if doc: r+='; documentation files named with: '+', '.join(doc[:4])
        if not main: r+='; most named: '+', '.join(x for x,_ in al.most_common(4))
        return r
    f=[n for n,p in NAMES if re.search(p,re.sub(r'[\s*]+',' ',t),re.I)]
    return 'free text, names: '+', '.join(f) if f else 'free text without a known licence name'
rows=[]
for l in open(Q/'dl/a.jsonl',encoding='utf-8'):
    d=json.loads(l)
    if d['id'] not in part: continue
    t=(Q/'dl/a'/d['id']/'copyright').read_text(encoding='utf-8',errors='replace')
    if not t:
        try:
            p=re.sub(r'^.*?/pool/','pool/',d['url']).rsplit('/',1)[0]; v=re.sub(r'^\d+:','',d['version']); t=urllib.request.urlopen(f"http://changelogs.ubuntu.com/changelogs/{p}/{d['source']}_{v}/copyright",timeout=30).read().decode('utf-8','replace'); (Q/'dl/a'/d['id']/'copyright').write_text(t,encoding='utf-8')
        except Exception as e: print('no copyright file',d['id'],e)
    rows.append((d['id'],part[d['id']],d['project'],(d['release']+' '+d['package']+' '+d['version']).strip() or '-',d['component'] or '-',d['url'],d['file'],d['sha256'],licence(t) if t else 'no copyright file'))
rows.sort()
(Q/'manuals.tsv').write_text('id\tsplit\tproject\tpackage\tcomponent\turl\tfile\tsha256\tlicence\n'+''.join('\t'.join(r)+'\n' for r in rows),encoding='utf-8')
print(len(rows)); print(collections.Counter(r[-1].split(';')[0][:50] for r in rows).most_common(40)); print('multiverse:',[r[0] for r in rows if r[4]=='multiverse'])
