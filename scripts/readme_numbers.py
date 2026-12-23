"""Writes the numbers of eval/results/*-test.json into the tables of README.md and model/README.md (never by hand)."""
import json, re
M = {s: json.load(open(f"eval/results/{s}-test.json"))["metrics"] for s in ("htpd-rerank", "htpd-words", "B3", "B1")}
def row(path, start, values, bold=False):
    s = open(path, encoding="utf-8").read()
    lines = s.split("\n"); at = [i for i, l in enumerate(lines) if l.startswith(start)]
    assert len(at) == 1, (path, start, at)
    new = start + "".join(f" **{v}** |" if bold else f" {v} |" for v in values)
    print("-", lines[at[0]]); print("+", new); lines[at[0]] = new
    open(path, "w", encoding="utf-8").write("\n".join(lines))
cols = ("recall@1", "recall@5", "page_accuracy", "answer_in_text")
for start, s, bold in (("| **HTPD reader** |", "htpd-rerank", True), ("| Plain word search over HTPD sections |", "B3", False), ("| Plain word search over 500-token chunks |", "B1", False)):
    row("README.md", start, [f"{M[s][c]:.2f}" for c in cols], bold)
for start, s in (("| without the re-ranker (`htpd-words`) |", "htpd-words"), ("| with the re-ranker (`htpd-rerank`, the default) |", "htpd-rerank")):
    row("model/README.md", start, [f"{M[s][c]:.3f}" for c in ("recall@1", "recall@5", "mrr", "page_accuracy", "answer_in_text")])
r = M["htpd-rerank"]
print("text handed to the AI: %.1f %% of the document; 'not in this file': %.1f %%" % (100 * r["tokens_vs_whole"], 100 * r["not_found_accuracy"]))
