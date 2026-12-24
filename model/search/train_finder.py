"""Trains the finder: the table that says what a text is about.

    python -m model.search.train_finder SCORES.jsonl --out finder.npy [--hold DOC ...]

A question and the passage that answers it shall point the same way, a question and the other passages shall not. It
starts from a free table of word vectors. Some minutes on a processor. Needs PyTorch.
"""

from __future__ import annotations

import argparse
import json
import random
from pathlib import Path

import numpy as np
import torch
import torch.nn.functional as F
from torch import nn

from .get_models import FINDER, first_directions, word_vectors
from .word_pieces import WordPieces

RIGHT_ABOVE, WRONG_BELOW = 1.0, -1.0    # scores of the teacher
WRONG = 6                               # wrong passages for each question


class Table(nn.Module):
    """The free table, what the training adds to it, a weight for each word piece, and the directions that are kept."""

    def __init__(self, width: int) -> None:
        super().__init__()
        start = word_vectors()
        self.register_buffer("start", torch.tensor(start))
        self.change = nn.Embedding(*start.shape)
        nn.init.zeros_(self.change.weight)
        self.weight = nn.Parameter(torch.zeros(len(start)))
        self.directions = nn.Parameter(torch.tensor(first_directions(start, width)))
        self.sharp = nn.Parameter(torch.tensor(3.0))

    def finished(self) -> np.ndarray:
        with torch.no_grad():
            return ((self.start + self.change.weight) * torch.exp(self.weight)[:, None] @ self.directions).numpy()

    def forward(self, texts: list[list[int]]) -> torch.Tensor:
        length = torch.tensor([len(t) for t in texts])
        pieces = torch.tensor([p for t in texts for p in t], dtype=torch.long)
        rows = (self.start[pieces] + self.change(pieces)) * torch.exp(self.weight[pieces])[:, None]
        owner = torch.repeat_interleave(torch.arange(len(texts)), length)
        sums = torch.zeros(len(texts), rows.shape[1]).index_add(0, owner, rows)
        return F.normalize(sums @ self.directions, dim=1)


def train(table: Table, examples: list[tuple[list, list, list]], *, rounds: int, speed: float, stay: float, at_once: int = 128,
          seed: int = 1) -> Table:
    """examples: (question, right passages, wrong passages), all as word pieces. `stay` holds the table near its start."""
    rng = random.Random(seed)
    torch.manual_seed(seed)
    way = torch.optim.Adam(table.parameters(), lr=speed)
    steps = max(1, len(examples) // at_once * rounds)
    step = 0
    for n in range(rounds):
        rng.shuffle(examples)
        total = count = 0
        for i in range(0, len(examples) - at_once + 1, at_once):
            group = examples[i:i + at_once]
            asked = table([q for q, _, _ in group])
            right = table([rng.choice(r) for _, r, _ in group])     # the right ones of the others are wrong for this one
            wrong = table([p for _, _, w in group for p in rng.choices(w, k=WRONG)]).view(len(group), WRONG, -1)
            close = torch.cat([asked @ right.T, (asked[:, None] * wrong).sum(2)], 1) * torch.exp(table.sharp)
            used = [p for q, _, _ in group for p in q]
            loss = F.cross_entropy(close, torch.arange(len(group)))
            loss = loss + stay * (table.change.weight[used] ** 2).sum(1).mean() + 0.02 * (table.weight[used] ** 2).mean()
            loss.backward()
            way.step()
            way.zero_grad()
            step += 1
            total, count = total + loss.item(), count + 1
            for group_ in way.param_groups:
                group_["lr"] = speed * max(0.05, 1 - step / steps)
        print(f"round {n + 1} of {rounds}, loss {total / max(1, count):.3f}", flush=True)
    return table


def main() -> None:
    a = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    a.add_argument("scores", type=Path, help="what model.search.label wrote")
    a.add_argument("--out", type=Path, required=True)
    a.add_argument("--hold", nargs="*", default=[], help="documents that stay out, for a test")
    a.add_argument("--width", type=int, default=128, help="numbers for each word piece")
    a.add_argument("--rounds", type=int, default=10)
    a.add_argument("--speed", type=float, default=2e-3)
    a.add_argument("--stay", type=float, default=0.1)
    a.add_argument("--threads", type=int, default=4)
    args = a.parse_args()
    torch.set_num_threads(args.threads)
    pieces = WordPieces.of_finder(FINDER)
    examples = []
    for e in map(json.loads, open(args.scores, encoding="utf-8")):
        if e["doc"] in args.hold or not e["answerable"]:
            continue
        cut = [pieces.cut(t) for t in e["texts"]]
        right = [c for i, (c, s) in enumerate(zip(cut, e["scores"])) if c and (i < e["right"] or s > RIGHT_ABOVE)]
        wrong = [c for i, (c, s) in enumerate(zip(cut, e["scores"])) if c and i >= e["right"] and s < WRONG_BELOW]
        asked = pieces.cut(e["q"])
        if asked and right and wrong:
            examples.append((asked, right, wrong))
    print(len(examples), "questions")
    np.save(args.out, train(Table(args.width), examples, rounds=args.rounds, speed=args.speed, stay=args.stay).finished())


if __name__ == "__main__":
    main()
