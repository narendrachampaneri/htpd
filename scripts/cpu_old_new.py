import subprocess,sys,resource,os
exes=sys.argv[1].split(','); args=sys.argv[2:]; best={e:1e9 for e in exes}
for _ in range(7):
    for exe in exes:   # in turns, so that both see the same machine
        a=resource.getrusage(resource.RUSAGE_CHILDREN)
        for f in args: subprocess.run([exe,'convert',f,'--single','-o','/tmp/htpd-work/ev/t','--force','-q','--figures','off','--ocr','off'],check=True)
        b=resource.getrusage(resource.RUSAGE_CHILDREN); best[exe]=min(best[exe],b.ru_utime+b.ru_stime-a.ru_utime-a.ru_stime)
print(len(args),'files, processor time:',{os.path.basename(k):round(v,3) for k,v in best.items()})
