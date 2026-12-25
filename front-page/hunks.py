"""hunks.py REGEX files...: stages only the hunks (without context) whose text matches; prints how many."""
import re,subprocess,sys
rx,files=re.compile(sys.argv[1],re.S),sys.argv[2:]
for f in files:
    d=subprocess.run(['git','diff','-U0','--',f],capture_output=True,text=True).stdout
    head,*h=re.split(r'(?m)^(?=@@ )',d); take=[x for x in h if rx.search(x)]
    if take: subprocess.run(['git','apply','--cached','--unidiff-zero','-'],input=head+''.join(take),text=True,check=True)
    print(f,len(take),'of',len(h))
