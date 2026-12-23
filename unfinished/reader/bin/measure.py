"""Measure a system on a split WITHOUT writing eval/results or eval/report.md.
Prints only the summary numbers (never a single test question)."""
import sys
from pathlib import Path
W = Path("/tmp/htpd-work/wt/reader")
sys.path[:0] = [str(W / "reader"), str(W)]
import eval.systems_htpd  # noqa
from eval import harness
from eval.systems import Context
qs = sorted((W / "eval/questions").glob("*.jsonl"))
systems = sys.argv[1].split(",")
splits = sys.argv[2].split(",")
bundles = Path(sys.argv[3]) if len(sys.argv) > 3 else W / "eval/bundles"
for split in splits:
    for s in systems:
        r = harness.evaluate(s, split, qs, bundles, Context(), save=False)
        m = r["metrics"]
        print(f"{split:5} {s:12} n={m['questions']} R@1 {m['recall@1']:.3f} R@5 {m['recall@5']:.3f} R@10 {m['recall@10']:.3f} "
              f"MRR {m['mrr']:.3f} page {m['page_accuracy']:.3f} nf {m['not_found_accuracy']:.3f} false-nf {m['false_not_found']:.3f} "
              f"text {m['answer_in_text']:.3f} tokens {m['tokens_mean']:.0f} ms {m['ms_per_question']:.1f}")
