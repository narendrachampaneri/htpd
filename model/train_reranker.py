"""Train the re-ranker (reader/htpd_reader/rerank.py) on TRAINING documents only.

    python -m model.train_reranker eval/bundles/riscv-isa.htpd eval/bundles/riscv-sbi.htpd ...
                                   [--questions model/train_questions/*.jsonl]
                                   [--out reader/htpd_reader/rerank.json] [--seed 0]
    python -m model.train_reranker --leave-one-out eval/bundles/riscv-isa.htpd ...

The questions are the ones written for the training documents
(model/train_questions/) and the ones made from them by rules
(model/questions.py: section titles, table cells, rare terms). For each, the
retriever finds its 20 candidates, and each candidate gets the features of
rerank.py. A few very small neural networks (numpy only; one hidden layer of
2 units each, started from different seeds) learn to give the right section
the highest score among the candidates of its question (a softmax over the
candidates: the "listwise" loss). Their scores are averaged, which keeps the
result steady.

Questions whose right section is not among the 20 teach nothing and are left
out. Title questions count less: their answer is in the title, which makes
them too easy and would teach the model to trust titles too much. A written
question counts more than one made by a rule. A section that holds the same
words of the answer as the right one is neither right nor wrong: it is left
out of the candidates.

--leave-one-out writes nothing: each document in turn is held back, the
networks learn from the others, and the written questions of the document held
back are measured. That tells whether a change helps on a manual the networks
have never seen.

Test and tuning documents are refused by name and by the SHA-256 of their PDF
(AGENTS.md rule 10). The settings (network size, which training manuals) were
chosen on the tuning split; the test split is measured once.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import numpy as np

from htpd_reader import open_bundle
from htpd_reader.rerank import FEATURES, WEIGHTS, Features
from htpd_reader.retriever import Retriever, Settings

from .questions import TRAIN_QUESTIONS, file_questions, refuse_test_documents, rule_questions

SOURCE_WEIGHT = {"title": 0.3, "table": 1.0, "term": 1.0, "file": 3.0}
KEEP = 20
HIDDEN = 2  # 4 and 16 were no better on manuals held back from the training, and worse on the tuning split
NETS = 5
EPOCHS = 20
FAMILIES = ({"pulpino", "pulpissimo"},)  # manuals that share text are held back together


class Data:
    def __init__(self) -> None:
        self.x: list[np.ndarray] = []  # one (candidates x features) array per question
        self.y: list[np.ndarray] = []  # 1 for the right section
        self.w: list[float] = []  # weight of the question
        self.doc: list[str] = []  # its document
        self.file: list[bool] = []  # a written question
        self.lost: dict[str, int] = {}  # document -> written questions whose right section is not among the candidates


def examples(paths: list[Path], questions: list[Path] | None = None) -> Data:
    bundles = {p.name.removesuffix(".htpd"): open_bundle(p) for p in paths}
    refuse_test_documents(bundles)
    d = Data()
    for name, b in bundles.items():
        r = Retriever(b, Settings(rerank=False))
        feats = Features(r)
        qs = [*rule_questions(b), *file_questions(b, name, questions or [])]
        used = 0
        for q in qs:
            cands = r.retrieve(q.question, k=KEEP).candidates
            rows = feats.of(q.question, cands)  # of all candidates: some features compare them with each other
            keep = [i for i, c in enumerate(cands) if c.node.id not in q.same]
            labels = np.array([1.0 if cands[i].node.id in (q.gold, *q.also) else 0.0 for i in keep])
            if not labels.any() or len(keep) < 2:
                if q.source == "file":
                    d.lost[name] = d.lost.get(name, 0) + 1
                continue
            d.x.append(np.array([rows[i] for i in keep]))
            d.y.append(labels)
            d.w.append(SOURCE_WEIGHT.get(q.source, 1.0))
            d.doc.append(name)
            d.file.append(q.source == "file")
            used += 1
        print(f"{name}: {used} of {len(qs)} questions have the right section among {KEEP}", file=sys.stderr)
    return d


def train_net(d: Data, idx: list[int], mean: np.ndarray, scale: np.ndarray, seed: int,
              hidden: int = HIDDEN, epochs: int = EPOCHS, lr: float = 3e-3, l2: float = 1e-4,
              batch: int = 64) -> dict[str, list]:
    rng = np.random.default_rng(seed)
    n = len(FEATURES)
    params = [rng.normal(0, 1 / np.sqrt(n), (n, hidden)), np.zeros(hidden), rng.normal(0, 1 / np.sqrt(hidden), hidden)]
    m1 = [np.zeros_like(p) for p in params]
    m2 = [np.zeros_like(p) for p in params]
    t = 0
    order = np.array(idx)
    for _ in range(epochs):
        rng.shuffle(order)
        for start in range(0, len(order), batch):
            qs = order[start:start + batch]
            grads = [np.zeros_like(p) for p in params]
            for q in qs:
                z = (d.x[q] - mean) / scale
                pre = z @ params[0] + params[1]
                h = np.maximum(pre, 0.0)
                o = h @ params[2]
                e = np.exp(o - o.max())
                go = (e / e.sum() - d.y[q] / d.y[q].sum()) * d.w[q] / len(qs)
                grads[2] += h.T @ go
                gh = np.outer(go, params[2]) * (pre > 0)
                grads[0] += z.T @ gh
                grads[1] += gh.sum(axis=0)
            t += 1
            for i, g in enumerate(grads):
                if i != 1:
                    g = g + l2 * params[i]
                m1[i] = 0.9 * m1[i] + 0.1 * g
                m2[i] = 0.999 * m2[i] + 0.001 * g * g
                params[i] -= lr * (m1[i] / (1 - 0.9 ** t)) / (np.sqrt(m2[i] / (1 - 0.999 ** t)) + 1e-8)
    return {"w1": [[round(float(v), 6) for v in row] for row in params[0]],
            "b1": [round(float(v), 6) for v in params[1]], "w2": [round(float(v), 6) for v in params[2]]}


def scores(nets: list[dict[str, list]], x: np.ndarray, mean: np.ndarray, scale: np.ndarray) -> np.ndarray:
    z = (x - mean) / scale
    return sum(np.maximum(z @ np.array(n["w1"]) + np.array(n["b1"]), 0) @ np.array(n["w2"]) for n in nets) / len(nets)


def places(d: Data, idx: list[int], score) -> list[int]:
    """The place of the first right section of each question, from 1."""
    out = []
    for q in idx:
        order = np.argsort(-score(d.x[q]), kind="stable")
        out.append(1 + int(np.argmax(d.y[q][order])))
    return out


def measured(ranks: list[int], lost: int = 0) -> str:
    n = max(len(ranks) + lost, 1)
    return (f"R@1 {sum(r == 1 for r in ranks) / n:.3f}  R@5 {sum(r <= 5 for r in ranks) / n:.3f}  "
            f"MRR {sum(1 / r for r in ranks) / n:.3f}")


def train(d: Data, idx: list[int], nets: int = NETS, seed: int = 0) -> tuple[list[dict[str, list]], np.ndarray, np.ndarray]:
    allx = np.vstack([d.x[q] for q in idx])
    mean = allx.mean(axis=0)
    scale = allx.std(axis=0)
    scale[scale == 0] = 1.0
    return [train_net(d, idx, mean, scale, seed + k) for k in range(nets)], mean, scale


def leave_one_out(d: Data, nets: int = NETS, seed: int = 0) -> tuple[list[int], list[int]]:
    """Places of the right sections of the written questions, each by networks
    that never saw its document: (word search, re-ranked)."""
    fused = FEATURES.index("fused_rank")
    before: list[int] = []
    after: list[int] = []
    done: set[str] = set()
    for name in dict.fromkeys(d.doc):
        if name in done:
            continue
        group = next((f for f in FAMILIES if name in f), {name})
        done |= group
        held = [q for q in range(len(d.x)) if d.doc[q] in group and d.file[q]]
        rest = [q for q in range(len(d.x)) if d.doc[q] not in group]
        if not held or not rest:
            continue
        ws, mean, scale = train(d, rest, nets, seed)
        b = places(d, held, lambda x: x[:, fused])
        a = places(d, held, lambda x: scores(ws, x, mean, scale))
        lost = sum(d.lost.get(n, 0) for n in group)
        print(f"{'+'.join(sorted(group)):20} {len(held) + lost:3} questions  word search {measured(b, lost)}"
              f"   re-ranked {measured(a, lost)}", flush=True)
        before += b
        after += a
    return before, after


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("bundles", nargs="+", type=Path)
    ap.add_argument("--out", type=Path, default=WEIGHTS)
    ap.add_argument("--nets", type=int, default=NETS)
    ap.add_argument("--seed", type=int, default=0)
    ap.add_argument("--questions", nargs="*", type=Path, default=sorted(TRAIN_QUESTIONS.glob("*.jsonl")))
    ap.add_argument("--leave-one-out", action="store_true")
    a = ap.parse_args(argv)
    d = examples(a.bundles, a.questions)
    if a.leave_one_out:
        before, after = leave_one_out(d, a.nets, a.seed)
        lost = sum(d.lost.values())
        print(f"{'all, each held back':20} {len(after) + lost:3} questions  word search {measured(before, lost)}"
              f"   re-ranked {measured(after, lost)}")
        return 0
    every = list(range(len(d.x)))
    nets, mean, scale = train(d, every, a.nets, a.seed)
    out = {"features": list(FEATURES), "mean": [round(float(v), 6) for v in mean],
           "scale": [round(float(v), 6) for v in scale], "nets": nets,
           "trained_on": [p.name for p in a.bundles], "questions": len(every), "written": sum(d.file)}
    a.out.write_text(json.dumps(out) + "\n", encoding="utf-8")
    print(f"wrote {a.out}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
