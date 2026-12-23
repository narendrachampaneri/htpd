"""Does search by meaning help? Fuse the reader's own order with the order by meaning. Weights are chosen on TUNE; TEST is looked at once with the chosen weight.
usage: sem.py SPLIT w1 w2 ..."""
import sys, pickle, collections
sys.path[:0] = ["/home/user/htpd/reader", "/home/user/htpd"]
from pathlib import Path
import eval.systems_htpd
from eval import harness
from eval.questions import load
from htpd_reader import open_bundle
from htpd_reader.ask import Asker
from htpd_reader.retriever import Settings
split = sys.argv[1]; W = [float(x) for x in sys.argv[2:]]; E = Path("/home/user/htpd/eval"); docs = harness.doc_splits()
Q = [q for q in load(sorted((E/"questions").glob("*.jsonl"))) if harness.split_of(q, docs) == split and q.kind != 4]
emb = pickle.load(open(f"/tmp/htpd-work/ev/emb-{split}.pkl", "rb")); A = {}; rows = []
for q in Q:
    if q.bundle not in A: A[q.bundle] = Asker(open_bundle(E/"bundles"/f"{q.bundle}.htpd"), Settings(not_found_below=.17))
    r = A[q.bundle].ask(q.question); V, own, ids, _ = emb[q.bundle]; s = V @ emb["_q"][q.id]; best = {}
    for i, v in zip(own, s): best[i] = max(best.get(i, -1), float(v))
    order = sorted(best, key=lambda i: -best[i]); rows.append((q, [n.id for n in r.ranked], [ids[i] for i in order], r.not_found))
def m(rk): k = next((i for i, x in enumerate(rk[1], 1) if x in rk[0].gold_sections), 999); return k
def show(name, ks): n = len(ks); print(f"{split:5} {name:34} R@1 {sum(k==1 for k in ks)/n:.3f}  R@5 {sum(k<=5 for k in ks)/n:.3f}  R@10 {sum(k<=10 for k in ks)/n:.3f}  (n={n})")
base = [m((q, h)) for q, h, s, nf in rows]; show("reader today", base); show("meaning only", [m((q, s)) for q, h, s, nf in rows])
for w in W:
    ks = []
    for q, h, s, nf in rows:
        rh = {x: i for i, x in enumerate(h, 1)}; rs = {x: i for i, x in enumerate(s[:50], 1)}; f = {x: 1/(10+rh.get(x, 80)) + w/(10+rs.get(x, 80)) for x in {*rh, *rs}}
        ks.append(m((q, sorted(f, key=lambda x: -f[x]))))
    show(f"both, weight of meaning {w}", ks); print(f"        better first place: {sum(a!=1 and b==1 for a,b in zip(base,ks))}, worse: {sum(a==1 and b!=1 for a,b in zip(base,ks))}")
deep = [(q.id, b, m((q, s))) for (q, h, s, nf), b in zip(rows, base) if b > 5]
print("   not in the reader's first five:", len(deep), " of these meaning puts in its first five:", sum(k <= 5 for _, _, k in deep))
