"""Run one system on one split without touching eval/results; dump per-question rows."""
import sys, json
sys.path[:0] = ["/home/user/htpd/reader", "/home/user/htpd"]
from pathlib import Path
import eval.systems_htpd
from eval import harness
from eval.questions import load
from eval.systems import REGISTRY, Context, whole_text
from htpd_reader import open_bundle
from htpd_reader.tokens import count_tokens
import os
if os.environ.get('RR_WEIGHTS'):
    import htpd_reader.rerank as R
    R.Reranker.load.__func__.__defaults__ = (Path(os.environ['RR_WEIGHTS']),)
name, split = sys.argv[1], sys.argv[2]
E = Path("/home/user/htpd/eval"); B = Path(sys.argv[3]) if len(sys.argv) > 3 else E / "bundles"
docs = harness.doc_splits()
qs = [q for q in load(sorted((E/"questions").glob("*.jsonl"))) if harness.split_of(q, docs) == split]
rows = harness.run(REGISTRY[name], qs, B, Context())
whole = {b: count_tokens(whole_text(open_bundle(B/f"{b}.htpd"))) for b in {q.bundle for q in qs}}
m = harness.measure(REGISTRY[name], rows, whole)
json.dump({"metrics": m, "rows": [dict(id=r.q.id, kind=r.q.kind, q=r.q.question, answers=list(r.q.answers), gold=list(r.q.gold_sections), pages=list(r.q.gold_pages), rank=r.rank(), top=r.ranked[:3], top_page=r.top_page, nf=r.not_found, has=r.has_answer) for r in rows]}, open(f"/tmp/htpd-work/ev/{name}-{split}{("-" + sys.argv[4]) if len(sys.argv) > 4 else ""}.json", "w"), indent=1)
f = lambda x: "-" if x is None else f"{x:.3f}"
print(f"{name:12} {split:5} n={m['questions']} R@1 {f(m['recall@1'])} R@5 {f(m['recall@5'])} R@10 {f(m['recall@10'])} MRR {f(m['mrr'])} page {f(m['page_accuracy'])} notfound {f(m['not_found_accuracy'])} falseNF {f(m['false_not_found'])} answer {f(m['answer_in_text'])} tok {m['tokens_mean']:.0f}")
