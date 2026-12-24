"""Trains the judge: a small network learns to give the scores of the teacher.

    python -m model.search.train_judge SCORES.jsonl --out judge.pt [--hold DOC ...]

For each question the network must order the passages as the teacher does, and put those first that the question was
written for. No graphics card needed: about 90 minutes on 4 processors for 8,000 questions. Needs PyTorch.
"""

from __future__ import annotations

import argparse
import json
import random
import time
from pathlib import Path

import torch
import torch.nn.functional as F

from .get_models import JUDGE
from .network import Judge, batch
from .word_pieces import WordPieces

SOFT = 1.5              # the scores of the teacher are divided by this before they become shares
OF_RIGHT = 0.5          # how much the passages count that the question was written for; the rest is the teacher's order
OF_SIZE = 0.3           # how much the size of the score counts, not only the order
DROP = 0.1


def loss_of(scores: torch.Tensor, teacher: torch.Tensor, right: int) -> torch.Tensor:
    """For one question. The first `right` passages are the right ones; 0 when the document does not answer."""
    goal = F.softmax(teacher / SOFT, 0)
    if right:
        first = torch.zeros(len(goal))
        first[:right] = 1 / right
        goal = (1 - OF_RIGHT) * goal + OF_RIGHT * first
    order = -(goal * F.log_softmax(scores, 0)).sum()
    return order + OF_SIZE * F.binary_cross_entropy_with_logits(scores, torch.sigmoid(teacher))


def train(judge: Judge, examples: list[dict], pieces: WordPieces, *, speed: float, rounds: float, questions: int, passages: int,
          seed: int = 1) -> Judge:
    """`questions` at once, with at most `passages` passages each."""
    rng = random.Random(seed)
    torch.manual_seed(seed)
    known: dict[str, list[int]] = {}
    for e in examples:
        e["asked"] = pieces.cut(e["q"])
        e["cut"] = [known.setdefault(t, pieces.cut(t)) for t in e["texts"]]
    weights = [p for p in judge.parameters() if p.ndim > 1]
    others = [p for p in judge.parameters() if p.ndim <= 1]
    steps = int(len(examples) * rounds / questions)
    way = torch.optim.AdamW([dict(params=weights, weight_decay=0.01), dict(params=others, weight_decay=0)], lr=speed)
    plan = torch.optim.lr_scheduler.LambdaLR(way, lambda s: min(1, (s + 1) / (0.06 * steps + 1)) * max(0.02, 1 - s / steps))
    judge.train()
    judge.drop = DROP
    order: list[dict] = []
    start, total = time.time(), 0.0
    for step in range(1, steps + 1):
        if len(order) < questions:
            order = examples[:]
            rng.shuffle(order)
        group = [order.pop() for _ in range(questions)]
        pairs, parts = [], []
        for e in group:
            n = len(e["cut"])
            right = e["right"]
            some = [*range(right), *rng.sample(range(right, n), min(passages - right, n - right))]
            pairs += [(e["asked"], e["cut"][i]) for i in some]
            parts.append((torch.tensor([e["scores"][i] for i in some]), right))
        with torch.autocast("cpu", torch.bfloat16):
            scores = judge(*batch(pairs))
        scores, at, loss = scores.float(), 0, 0.0
        for teacher, right in parts:
            loss = loss + loss_of(scores[at:at + len(teacher)], teacher, right) / questions
            at += len(teacher)
        loss.backward()
        torch.nn.utils.clip_grad_norm_(judge.parameters(), 1.0)
        way.step()
        way.zero_grad()
        plan.step()
        total += loss.item()
        if step % 200 == 0 or step == steps:
            print(f"step {step} of {steps}, loss {total / ((step - 1) % 200 + 1):.3f}, {(time.time() - start) / 60:.0f} minutes", flush=True)
            total = 0.0
    return judge.eval()


def main() -> None:
    a = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    a.add_argument("scores", type=Path, help="what model.search.label wrote")
    a.add_argument("--out", type=Path, required=True)
    a.add_argument("--start", type=Path, default=JUDGE, help="the network to start from")
    a.add_argument("--hold", nargs="*", default=[], help="documents that stay out, for a test")
    a.add_argument("--speed", type=float, default=4e-5)
    a.add_argument("--rounds", type=float, default=3)
    a.add_argument("--questions", type=int, default=6)
    a.add_argument("--passages", type=int, default=10)
    a.add_argument("--threads", type=int, default=4)
    args = a.parse_args()
    torch.set_num_threads(args.threads)
    examples = [e for e in map(json.loads, open(args.scores, encoding="utf-8")) if e["doc"] not in args.hold and len(e["texts"]) >= 6]
    print(len(examples), "questions about", len({e["doc"] for e in examples}), "documents")
    judge = train(Judge.open(args.start), examples, WordPieces.of_judge(JUDGE), speed=args.speed, rounds=args.rounds,
                  questions=args.questions, passages=args.passages)
    judge.save(args.out)


if __name__ == "__main__":
    main()
