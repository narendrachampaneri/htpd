"""How often is the right section among the first k of word search? (training documents, my questions)"""
from common import *
from collections import Counter
from htpd_reader import open_bundle
from htpd_reader.retriever import Retriever, Settings
from eval.questions import load
tot = Counter(); n = 0
for name in TRAIN:
    b = open_bundle(bundle_path(name)); r = Retriever(b, Settings(rerank=False)); rr = r.with_settings(rerank=True)
    c = Counter(); qs = load([R / "q" / f"{name}.jsonl"])
    nf = 0
    for q in qs:
        res = r.retrieve(q.question, k=50); ids = res.ids
        pos = next((i for i, s in enumerate(ids, 1) if s in q.gold_sections), None)
        res2 = rr.retrieve(q.question, k=20); pos2 = next((i for i, s in enumerate(res2.ids, 1) if s in q.gold_sections), None)
        nf += res2.not_found
        for k in (1, 5, 10, 20, 30, 50):
            c[k] += bool(pos and pos <= k)
        c["r1"] += bool(pos2 and pos2 == 1); c["r5"] += bool(pos2 and pos2 <= 5)
    c["nf"] = nf
    tot += c; n += len(qs)
    print(f"{name:12} {len(b.sections):4} sections {len(qs):3} questions  words @1 {c[1]/len(qs):.2f} @5 {c[5]/len(qs):.2f} @10 {c[10]/len(qs):.2f} @20 {c[20]/len(qs):.2f} @30 {c[30]/len(qs):.2f} @50 {c[50]/len(qs):.2f} | shipped re-ranker @1 {c['r1']/len(qs):.2f} @5 {c['r5']/len(qs):.2f} | says not found {nf}")
print("all", n, {k: round(v / n, 3) for k, v in tot.items()})
