"""Candidates and features of all questions of the training documents and of the tuning split -> cache/DOC.npz"""
from ext import *
import numpy as np, pickle, time
from eval.questions import load
from model.questions import rule_questions
from htpd_reader import open_bundle
only = sys.argv[1].split(",") if len(sys.argv) > 1 else TRAIN + TUNE
tag = sys.argv[2] if len(sys.argv) > 2 else "a"
K = 50
for name in only:
    t0 = time.time(); b = open_bundle(bundle_path(name)); L = Lab(b); out = []
    if name in TRAIN:
        qs = [(q.question, [q.gold], q.source, "") for q in rule_questions(b)]
        for q in load([R / "q" / f"{name}.jsonl"]): qs.append((q.question, q.gold_sections, "file", q))
    else:
        qs = [(q.question, q.gold_sections, "tune", q) for q in load([W / f"eval/questions/{name}.jsonl"]) if q.kind != 4]
    from eval.questions import norm
    for text, gold, src, q in qs:
        c = L.stage1(text, K)
        x = np.array(L.of(text, c), dtype=np.float32)
        y = np.array([1.0 if k.node.id in gold else 0.0 for k in c], dtype=np.float32)
        also = np.zeros(len(c), dtype=np.float32)
        if q:  # other sections that hold every part of the same answer: neither right nor wrong
            also = np.array([1.0 if k.node.id not in gold and all(norm(a) in norm(k.node.text) for a in q.answers) else 0.0 for k in c], dtype=np.float32)
        out.append((text, src, x, y, also, getattr(q, "kind", 0)))
    pickle.dump(out, open(R / "lab/cache" / f"{name}-{tag}.pkl", "wb"))
    from collections import Counter
    print(f"{name:12} {len(out)} questions {dict(Counter(o[1] for o in out))} right section among {K}: {np.mean([o[3].any() for o in out]):.3f}  {time.time()-t0:.1f} s", flush=True)
