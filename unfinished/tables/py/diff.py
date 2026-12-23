"""diff.py A B : compares two scored runs article by article (only what changed)."""
import sys, json, collections
from score import total, show
T0 = "/tmp/htpd-work/tables-work/out/"
a, b = (json.load(open(T0 + n + ".json")) for n in sys.argv[1:3])
ids = sorted(set(a) & set(b)); a = {i: a[i] for i in ids}; b = {i: b[i] for i in ids}
show(sys.argv[1], a); show(sys.argv[2], b)
better = worse = 0; rows = []
for i in ids:
    d = b[i]["art_cells_ok"] - a[i]["art_cells_ok"]; dt = b[i]["art_tables_ok"] - a[i]["art_tables_ok"]
    others = {k: (a[i][k], b[i][k]) for k in ("art_heads_ok", "art_heads_false", "art_paras_ok", "art_signs_ok", "art_signs_extra") if a[i][k] != b[i][k]}
    if d or dt or others: rows.append((d, dt, i, a[i]["art_cells"], others, [(k, x[1], y[1], x[0]) for k, (x, y) in enumerate(zip(a[i]["tables_each"], b[i]["tables_each"])) if x[1] != y[1]]))
rows.sort()
print("articles with more cells:", sum(r[0] > 0 for r in rows), " fewer cells:", sum(r[0] < 0 for r in rows), " only other numbers:", sum(r[0] == 0 for r in rows))
n = int(sys.argv[3]) if len(sys.argv) > 3 else 25
for r in rows[:n] + ([("...",)] if len(rows) > 2 * n else []) + rows[max(n, len(rows) - n):]: print(*r)
