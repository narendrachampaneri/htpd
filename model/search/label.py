"""The teacher: a large free network reads every question with about 17 candidate passages and gives each a score.

    python -m model.search.label QUESTIONS.jsonl --docs DIR --out model/data/search/scores.jsonl

Slow: about 60 questions in a minute on 4 processors, no graphics card needed. It can be stopped and started again; it
goes on where it was. A line of the result holds all that the training needs: the question, the texts of the passages
(the right ones first, `right` says how many) and their scores. Needs PyTorch and transformers.
"""

from __future__ import annotations

import argparse
import json
import random
from collections import defaultdict
from pathlib import Path

import numpy as np
import torch
from transformers import AutoModelForSequenceClassification, AutoTokenizer

from eval.questions import norm

from .candidates import Document, Finder
from .get_models import FINDER, TEACHER, first_table

LONGEST = 200           # word pieces that the teacher reads
RIGHT = 3               # right passages of a question at most
WRONG = ((0, 7, 7), (7, 30, 5), (30, 200, 3))   # of the other candidates: from place, to place, how many


class Teacher:
    def __init__(self, folder: Path) -> None:
        self.pieces = AutoTokenizer.from_pretrained(folder)
        self.network = AutoModelForSequenceClassification.from_pretrained(folder, dtype=torch.float32).eval()

    @torch.no_grad()
    def scores(self, pairs: list[tuple[str, str]], at_once: int = 32) -> list[float]:
        order = sorted(range(len(pairs)), key=lambda i: len(pairs[i][1]))
        out = [0.0] * len(pairs)
        for i in range(0, len(order), at_once):
            part = order[i:i + at_once]
            x = self.pieces([pairs[j][0] for j in part], [pairs[j][1] for j in part], padding=True, truncation="only_second",
                            max_length=LONGEST, return_tensors="pt")
            with torch.autocast("cpu", torch.bfloat16):
                y = self.network(**x).logits.float().view(-1)
            for j, score in zip(part, y.tolist()):
                out[j] = score
        return out


def choose(question: dict, document: Document) -> tuple[list[int], int]:
    """The passages that the teacher reads for a question, and how many of them, the first ones, are right."""
    rng = random.Random(question["doc"] + question["q"])
    candidates = document.candidates(question["q"])
    right = list(question["p"])
    answer = norm(question["a"] or "")
    if len(answer) > 12:
        right += [i for i in candidates if answer in norm(document.texts[i]) and i not in right][:2]
    others = [i for i in candidates if i not in right]
    picked = right[:RIGHT]
    for start, end, n in WRONG:
        some = others[start:end]
        picked += some if len(some) <= n else some[:n] if start == 0 else rng.sample(some, n)
    picked.append(rng.randrange(len(document.passages)))   # one from anywhere
    return list(dict.fromkeys(picked)), len(right[:RIGHT])


def main() -> None:
    a = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    a.add_argument("questions", type=Path)
    a.add_argument("--docs", type=Path, required=True, help="the documents, DOC.htpd")
    a.add_argument("--out", type=Path, required=True)
    a.add_argument("--finder", type=Path, help="a table made by train_finder; default: the one it starts from")
    a.add_argument("--threads", type=int, default=4)
    args = a.parse_args()
    torch.set_num_threads(args.threads)
    finder = Finder(FINDER, np.load(args.finder) if args.finder else first_table(128))
    teacher = Teacher(TEACHER)
    done = {(x["doc"], x["q"]) for x in map(json.loads, open(args.out, encoding="utf-8"))} if args.out.exists() else set()
    todo = defaultdict(list)
    for question in map(json.loads, open(args.questions, encoding="utf-8")):
        if (question["doc"], question["q"]) not in done:
            todo[question["doc"]].append(question)
    with open(args.out, "a", encoding="utf-8") as out:
        for n, (doc, questions) in enumerate(sorted(todo.items())):
            document = Document(args.docs / f"{doc}.htpd", finder)
            for question in questions:
                picked, right = choose(question, document)
                texts = [document.texts[i] for i in picked]
                scores = teacher.scores([(question["q"], t) for t in texts])
                line = dict(doc=doc, q=question["q"], answerable=question["answerable"], right=right if question["answerable"] else 0,
                            texts=texts, scores=[round(s, 3) for s in scores])
                out.write(json.dumps(line, ensure_ascii=False) + "\n")
            out.flush()
            print(f"{n + 1} of {len(todo)} documents", flush=True)


if __name__ == "__main__":
    main()
