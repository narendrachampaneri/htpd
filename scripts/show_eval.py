import json,sys
for f in sys.argv[1:]:
    d=json.load(open(f)); m=d['metrics']; print(f"{d['system']:12} {d['split']:5}", ' '.join(f"{k} {v:.3f}" if isinstance(v,float) else f"{k} {v}" for k,v in m.items() if k not in ('by_kind',) and not isinstance(v,(dict,list)))[:330])
