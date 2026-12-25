import subprocess,time,statistics as st,sys
P=sys.argv[1]; Q=["How many debug modules can a hart be connected to?","What happens when the reset button is pressed twice?","How long may an entry in the exception table be?","Which register holds the address of the trap handler?","What must software do before it changes the page table?"]
subprocess.run(['build/htpd','ask',P,'warm up'],stdout=subprocess.DEVNULL)
def run(*a):
    t=time.time(); subprocess.run(['build/htpd','ask',P,*a],stdout=subprocess.DEVNULL,check=True); return time.time()-t
for extra in (['--read','40'],['--read','60'],['--read','80'],['--read','100'],['--read','120'],['--fast']):
    try: one=[run(q,*extra) for q in Q for _ in range(3)]
    except subprocess.CalledProcessError: continue
    five=[run(*Q,*extra) for _ in range(3)]
    print(extra,'one question %.2f s (%.2f-%.2f)'%(st.median(one),min(one),max(one)),'| five together %.2f s'%st.median(five))
