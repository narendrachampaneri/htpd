"""Different places of two conversions of learning articles: small_diff.py OLD NEW DOC..."""
import sys,difflib,re
S='/tmp/htpd-work/data/'
for d in sys.argv[3:]:
    A,B=[[l for l in open(f'{S}{d}/{t}.htpd',errors='replace').read().split('\n') if not re.search('generated:|sha256',l)] for t in sys.argv[1:3]]; print('##',d); n=0
    for op,i1,i2,j1,j2 in difflib.SequenceMatcher(None,A,B,autojunk=False).get_opcodes():
        if op=='equal': continue
        for u,v in zip(A[i1:i2],B[j1:j2]):
            for o,a,b,x,y in difflib.SequenceMatcher(None,u,v,autojunk=False).get_opcodes():
                if o!='equal' and n<int(12): n+=1; print('  ',repr(u[max(0,a-22):a]+'['+u[a:b]+']'+u[b:b+12]),'→',repr('['+v[x:y]+']'))
