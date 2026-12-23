import sys,collections; sys.path.insert(0,'/tmp/htpd-work/scripts'); from curve import *
for f in sys.argv[1:]:
    net=net_of(f); ev,fe,lost=table(net); print(f,'right claim but changed:',[(c,round(a,2),round(b,4)) for a,b,c in sorted(fe,reverse=True) if a>.5 and b<.02])
    print('  lost code, wrong sign (>=.7):',collections.Counter(x for a,x in lost if a>=.7).most_common(60))
