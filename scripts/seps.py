"""Which character stands between a number at the start of a line and a title? (all lines of the real articles)"""
import pickle, re, collections, sys
D = "data/"
c = collections.Counter(); docs = collections.defaultdict(set); ex = collections.defaultdict(list); bars = collections.Counter()
for f in ("lines-train.pkl", "lines-test.pkl"):
    for r in pickle.load(open(D + f, "rb")):
        for m in r["meta"]:
            t = m[2]
            k = re.match(r"^(\d{1,2}(?:\.\d{1,2})*)\s*([^\w\s.,;:()\[\]\-–%/°'\"+=<>*×~&^])\s+(\w.*)$", t)
            if k:
                s = k.group(2); c[s] += 1; docs[s].add(r["id"]); ex[s].append(t[:70])
                if s == "|": bars["another bar in the title" if "|" in k.group(3) else "one bar"] += 1
for s, n in c.most_common(12): print(repr(s), hex(ord(s)), n, "lines in", len(docs[s]), "articles", ex[s][:4])
print(bars)
