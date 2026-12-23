"""lost.py A B ID : the rows of the true tables of one learning article that B has worse than A"""
import sys, json
sys.path.insert(0, '/tmp/htpd-work/tables-work/py')
T = '/tmp/htpd-work/tables-work/'
a, b, i = sys.argv[1:4]
i = i if i.startswith('PMC') else f'PMC{i}.1'
assert i not in open(T + 'unseen-ids.txt').read().split(), 'unseen article'
import subprocess
A = [t for t in json.load(open(T + f'out/{a}.fails.json')) if t['id'] == i]
B = [t for t in json.load(open(T + f'out/{b}.fails.json')) if t['id'] == i]
for x, y in zip(A, B):
    if x['found'] == y['found'] and len(sys.argv) < 5: continue
    print(f"## table {x['table']} page {x['page']}->{y['page']} found {x['found']} -> {y['found']} of {x['cells']}")
    for (g, w, row, line, pg), (g2, w2, row2, line2, pg2) in zip(x['detail'], y['detail']):
        if g2 < g or (len(sys.argv) > 4 and g2 < w2):
            print(f"   {g}/{w} -> {g2}   want {' | '.join(c[:28] for c in row)[:200]}")
            print(f"       {a}: {(line or '')[:200]}")
            print(f"       {b}: {(line2 or '')[:200]}")
