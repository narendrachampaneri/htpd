import sys
for l in open(sys.argv[1],errors='replace'):
    f=l.split()
    if f[0]!='SHAPE' or not f[2].startswith(sys.argv[2]) or f[5] in('empty','none'): continue
    print(f[2],f[3]); b=bytes.fromhex(f[5])
    for r in range(24): print(''.join(' .:-=+*#%@'[v*9//255] for v in b[r*24:r*24+24]))
