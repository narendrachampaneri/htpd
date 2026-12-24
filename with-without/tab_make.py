# Questions about cells of real tables. The right answer comes from the publisher's own file (XML), not from HTPD and not from a person.
import sys,glob,os,random,json,re
from xml.etree import ElementTree
sys.path.insert(0,'/home/user/htpd/tests/bench')
import articles as a
K=a.kind_of
def full(rows):
    """Every cell with its own text and, for covered places, the text of the wide or tall cell."""
    out=[];cover={}
    for r,tr in enumerate(rows):
        row=[]
        def fill():
            while (r,len(row)) in cover: row.append((cover[(r,len(row))],False))
        for td in tr:
            if K(td) not in('td','th'): continue
            fill(); w,t=int(td.get('colspan') or 1),int(td.get('rowspan') or 1); s=a.flat(td,{'tex-math'})
            for k in range(1,t):
                for c in range(w): cover[(r+k,len(row)+c)]=s
            row.append((s,True)); row+=[(s,False)]*(w-1)
        fill(); out.append(row)
    return out
def tables(xml):
    root=ElementTree.fromstring(xml)
    for w in root.iter():
        if K(w)!='table-wrap': continue
        lab=next((a.flat(e) for e in w if K(e)=='label'),''); cap=next((a.flat(e) for e in w if K(e)=='caption'),'')
        ts=[e for e in w.iter() if K(e)=='table']
        if len(ts)!=1 or not lab: continue
        h=[tr for e in ts[0] if K(e)=='thead' for tr in e if K(tr)=='tr']; b=[tr for e in ts[0] if K(e)=='tbody' for tr in e if K(tr)=='tr']
        if not h or len(b)<4: continue
        g=full(h+b); n=len(h); wide=max(map(len,g))
        if wide<4 or any(len(r)!=wide for r in g): continue
        yield lab.rstrip('.: '),cap,g[:n],g[n:],wide
def cells(xml):
    for lab,cap,head,body,wide in tables(xml):
        cols=[]
        for c in range(wide):
            p=[]
            for r in head:
                if r[c][0] and r[c][0] not in p: p.append(r[c][0])
            cols.append(' > '.join(p))
        labels=[r[0][0] for r in body]
        for r in body:
            name=r[0][0]
            if not name or not r[0][1] or labels.count(name)>1 or len(name)>70: continue
            if any(not own for _,own in r): continue          # no wide or tall cell in the row
            vals=[v for v,_ in r[1:]]
            if sum(bool(v) for v in vals)<2: continue
            gap=any(v=='' for v in vals)
            for c in range(1,wide):
                v=r[c][0]
                if not v or len(v)>40 or not re.search(r'\d',v) or vals.count(v)>1 or not cols[c] or cols.count(cols[c])>1 or len(cols[c])>120: continue
                yield dict(table=lab,caption=cap[:90],row=name,col=cols[c],answer=v,gap=gap,others=[x for x in vals if x and x!=v])
if __name__=='__main__':
    F='/home/user/htpd/build/articles/test/'; pool={}
    for x in sorted(glob.glob(F+'*.xml')):
        cs=list(cells(open(x,'rb').read()))
        if cs: pool[os.path.basename(x)[:-4]]=cs
    print('articles with usable tables',len(pool),'cells',sum(map(len,pool.values())),'cells in rows with an empty cell',sum(c['gap'] for v in pool.values() for c in v),'in articles',sum(any(c['gap'] for c in v) for v in pool.values()))
    rnd=random.Random(20261224); names=sorted(pool); gapn=[n for n in names if any(c['gap'] for c in pool[n])]; rest=[n for n in names if n not in gapn]
    rnd.shuffle(gapn); rnd.shuffle(rest); chosen=gapn[:8]+rest[:max(0,14-len(gapn[:8]))]; out={}
    for n in chosen:
        g=[c for c in pool[n] if c['gap']]; o=[c for c in pool[n] if not c['gap']]
        def take(cs,k):
            cs=cs[:]; rnd.shuffle(cs); r=[];rows=set()
            for c in cs:
                if (c['table'],c['row']) in rows: continue
                rows.add((c['table'],c['row'])); r.append(c)
                if len(r)==k: break
            return r
        q=take(g,4); q+=take(o,5 if not q else 2); out[n]=q
    json.dump(out,open('/tmp/claude-0/s/757132536798/scratchpad/ab/key/tables.json','w'),indent=1,ensure_ascii=False)
    print('chosen',len(out),'questions',sum(map(len,out.values())),'with gap',sum(c['gap'] for v in out.values() for c in v))
    for n,v in out.items():
        for c in v[:2]: print(n,c['table'],'|',c['row'][:40],'|',c['col'][:60],'=>',c['answer'],'| gap' if c['gap'] else '')
