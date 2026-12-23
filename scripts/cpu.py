"""cpu.py ROUNDS BINARY...: processor seconds for the 100 learning articles, the best round of each program"""
import sys,os,subprocess,resource,glob
S='/tmp/htpd-work/'; D=sorted(glob.glob(S+'cmp/dev/*/a.pdf')); best={}
for r in range(int(sys.argv[1])):
    for b in sys.argv[2:]:
        a=resource.getrusage(resource.RUSAGE_CHILDREN)
        for d in D: subprocess.run([b,'convert',d,'--single','-o',S+f'cpu{os.getpid()}.htpd','--force','--ocr','off','--figures','off','-q'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        z=resource.getrusage(resource.RUSAGE_CHILDREN); t=z.ru_utime+z.ru_stime-a.ru_utime-a.ru_stime; best[b]=min(best.get(b,9e9),t)
first=next(iter(best.values()))
for b,t in best.items(): print(f'{t:.2f} s  {100*(t/first-1):+.1f} %  {b.split("/")[-1] if "build" not in b else "/".join(b.split("/")[-3:])}')
