import json,sys; S='/tmp/htpd-work/chk/'; X={x:json.load(open(S+f'score2-{x}.json')) for x in sys.argv[1:]}
test={l.split()[0] for l in open('/home/user/htpd/tests/bench/articles.list') if ' test ' in l}
names=sys.argv[1:]
for a,b in [*zip(names,names[1:]),(names[0],names[-1])]:
    A,B=X[a],X[b]
    for k in ('art_cells_ok','art_tables_ok'):
        w=sorted((B[n][k]-A[n][k],n.split('/')[1] if n.split('/')[1] not in test else 'TEST') for n in A if B[n].get(k,0)<A[n].get(k,0)); g=[B[n][k]-A[n][k] for n in A if B[n].get(k,0)>A[n].get(k,0)]
        print(a,'->',b,k,'better',len(g),sum(g),'worse',len(w),sum(x[0] for x in w),w[:8])
