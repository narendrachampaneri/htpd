import sys,time,cProfile,pstats,signal; sys.path.insert(0,'/home/user/htpd/tests/bench')
import run_bench as rb
name=sys.argv[1]; pr=cProfile.Profile()
def stop(*a): raise TimeoutError
signal.signal(signal.SIGALRM,stop); signal.alarm(25); t=time.time(); pr.enable()
try: rb.analyse({'pdf':f'build/articles/dev/{name}.pdf','htpd':f'build/bench/work/articles/{name}.htpd'}); end='done'
except TimeoutError: end='STOPPED'
pr.disable(); st=pstats.Stats(pr)
print(name,end,round(time.time()-t,1),'s',[(round(v[3],1),k[2]) for k,v in sorted(st.stats.items(),key=lambda kv:-kv[1][3]) if k[2] not in ('analyse',)][:7])
