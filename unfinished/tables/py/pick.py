"""pick.py NAME LO HI N SEED [rows]: random tables with a recall in [LO,HI): the wanted rows and what the file has"""
import sys, json, random
T0 = "/tmp/htpd-work/tables-work/out/"
R = [t for t in json.load(open(T0 + sys.argv[1] + ".fails.json")) if t["cells"]]
lo, hi, n, seed = float(sys.argv[2]), float(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5]); m = int(sys.argv[6]) if len(sys.argv) > 6 else 6
s = [t for t in R if lo <= t["found"] / t["cells"] < hi]
random.seed(seed); s = random.sample(s, min(n, len(s)))
for t in s:
    print(f"\n## {t['id']} table {t['table']} ({t['rows']} rows x {t['cols']} columns) cells {t['cells']} found {t['found']} present {t['present']} page {t['page']}")
    k = 0
    for got, want, row, line, pg in t["detail"]:
        if want < 2 or got >= want: continue
        print(f"   want {got}/{want}: {' | '.join(x[:30] for x in row)[:230]}\n   got p{pg}: {line[:230] if line else None}")
        k += 1
        if k >= m: break
