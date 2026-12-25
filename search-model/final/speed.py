import time,torch,bert,sys
torch.set_num_threads(3); T=bert.tok('m/ce-l2h128'); q="How hot may the board get when it runs all day?"; p="Operating conditions. Parameter | Min | Max | Unit Junction temperature | -40 | 125 | C Storage temperature | -65 | 150 | C The device must not be used outside of these limits because the life of the part gets shorter and the timing is no longer guaranteed by the maker of the chip."
P=[(q,p)]*64
for n in ('ce-l2h128','ce-l4h384','ce-l6h384','teacher'):
    m=bert.load('m/'+n); x=bert.batch(T,P)
    for bf in (False,True):
        with torch.no_grad(), torch.autocast('cpu',torch.bfloat16,enabled=bf):
            m(*x); t=time.time(); k=2 if n=='teacher' else 5
            for _ in range(k): m(*x)
        a=(time.time()-t)/k/64*1000
        m.train(); opt=torch.optim.AdamW(m.parameters(),lr=1e-5); t=time.time()
        for _ in range(2):
            with torch.autocast('cpu',torch.bfloat16,enabled=bf): y=m(*x).float()
            y.sum().backward(); opt.step(); opt.zero_grad()
        b=(time.time()-t)/2/64*1000; m.eval(); print(n,'tokens',x[0].shape[1],'bf16' if bf else 'f32','ms per pair: read',round(a,2),'train',round(b,2),flush=True)
        if n=='teacher' and not bf: pass
