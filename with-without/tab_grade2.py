# Reads every form of answer line; "right" = the publisher's value stands in the answer; doubtful ones are printed for reading.
import json,re,sys,unicodedata
T='/tmp/claude-0/s/757132536798/scratchpad/ab/'; key=json.load(open(T+'key/tables.json'))
def norm(s):
    s=unicodedata.normalize('NFKC',s); s=re.sub(r"[−–—‐‑]","-",s).replace("∗","*"); s=re.sub(r'(?<=\d),(?=\d{3}(?!\d))','',s); return re.sub(r'[\s*†‡§#`"“”_]','',s).lower()
def has(v,s):
    v,s=norm(v),norm(s)
    if re.search(r'effective\d+/\d+$',v): v=re.sub(r'effective\d+/\d+$','',v)      # two lines in one cell: the first line is the value asked for
    return bool(re.search((r'(?<![\d.])' if v[:1].isdigit() else '')+re.escape(v)+r'(?!\d|\.\d)',s))
def segments(r,n):
    pos=[]; start=0
    for i in range(1,n+1):
        m=re.compile(rf'^\W*{i}\s*[|.:)\]]',re.M).search(r,start)
        pos.append((m.start(),m.end()) if m else None); start=m.end() if m else start
    out=[]
    for i,p in enumerate(pos):
        if not p: out.append(''); continue
        nxt=next((q[0] for q in pos[i+1:] if q),len(r)); out.append(r[p[1]:nxt].strip())
    return out
def grade(tag,arm):
    res=[]
    for n,cs in key.items():
        try: r=json.load(open(T+f'log/tab-{tag}-{arm}-{n}.json'))['result'] or ''
        except (OSError,KeyError): r=''
        for i,(c,s) in enumerate(zip(cs,segments(r,len(cs))),1):
            res.append((n,i,c,s,has(c['answer'],s),[o for o in c['others'] if len(norm(o))>2 and has(o,s) and norm(o) not in norm(c['answer'])]))
    return res
if __name__=='__main__':
    for tag in sys.argv[2:]:
        for arm in sys.argv[1]:
            g=grade(tag,arm); gp=[x for x in g if x[2]['gap']]
            print(f'== {tag} {arm}: right {sum(x[4] for x in g)} of {len(g)}; in rows with an empty cell {sum(x[4] for x in gp)} of {len(gp)}')
            for n,i,c,s,ok,o in g:
                if not ok or o: print(f"   {'WRONG' if not ok else 'look '} {n} {i} {c['table']} | {c['row'][:30]} | {c['col'][-40:]} | TRUE {c['answer'][:30]} | SAID {s[:150]!r} | other columns {o[:3]}")
