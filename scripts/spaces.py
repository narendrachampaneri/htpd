import collections,glob
for n in ('art','zoo'):
    L=[l.rstrip('\n').split('\t') for f in glob.glob(f'/tmp/htpd-work/spaces-{n}/*.txt') for l in open(f)]
    c=collections.Counter((chr(int(l[1],16)) if int(l[1],16)<0x900 else 'Indic') for l in L); d=collections.Counter(l[7] for l in L)
    print(n,len(L),'dropped spaces; letter before:',c.most_common(14)); print('   documents:',d.most_common(12))
    for who in ('latin','indic'):
        g=[float(l[3]) for l in L if (int(l[1],16)>=0x900)==(who=='indic')]
        if g: g.sort(); print('   ',who,len(g),'gap / font size: min',g[0],'median',g[len(g)//2],'max',g[-1])
