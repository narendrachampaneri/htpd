"""Breaks one line at a time in a copy of tests/bench and runs its tests: every broken version must fail."""
import subprocess,sys,shutil,tempfile,os
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
ROOT=Path('/home/user/htpd')
C=[l.rstrip('\n').split('\t') for l in open(sys.argv[1]) if l.strip()]
def one(c):
    f,name,a,b=c; t=Path(tempfile.mkdtemp(dir='/tmp/htpd-work'))
    shutil.copytree(ROOT/'tests/bench',t/'tests/bench',ignore=shutil.ignore_patterns('__pycache__')); (t/'tests/data').symlink_to(ROOT/'tests/data'); (t/'build').symlink_to(ROOT/'build')
    p=t/'tests/bench'/f; s=p.read_text()
    a,b=a.replace('\\n','\n'),b.replace('\\n','\n')
    if s.count(a)!=1: r=f'?? found {s.count(a)} times'
    else:
        p.write_text(s.replace(a,b)); x=subprocess.run([sys.executable,'tests/bench/test_bench.py'],cwd=t,capture_output=True,text=True,timeout=120); r='noticed' if x.returncode else 'NOT NOTICED'
    shutil.rmtree(t); return f'{r:14}{name}'
with ThreadPoolExecutor(4) as ex: print('\n'.join(ex.map(one,C)))
