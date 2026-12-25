"""Packs a finder and a judge into the file that goes into the program: model/htpd-search.bin.

    python -m model.search.pack --judge judge.pt --start-share 0.3 --unsure-below 1.25 --out model/htpd-search.bin

docs/ASK.md, "The file of the network", describes the file. Every row of a large table is stored in 8 bits with a step
of its own. Needs PyTorch.
"""

from __future__ import annotations

import argparse
import json
import struct
from pathlib import Path

import numpy as np

from .get_models import FINDER, JUDGE, finder_table
from .network import MOST, MOST_OF_QUESTION, Judge
from .word_pieces import WordPieces

PLACES = 256     # of the places a judge knows, those that a text of MOST word pieces can use, and some more
ALIGN = 64


class File:
    def __init__(self) -> None:
        self.tables: list[dict] = []
        self.data = bytearray()

    def full(self, name: str, a: np.ndarray) -> None:
        self.data.extend(bytes(-len(self.data) % ALIGN))
        kind = {"int8": "i8", "float32": "f32", "uint8": "u8"}[a.dtype.name]
        self.tables.append(dict(name=name, type=kind, shape=list(a.shape), at=len(self.data)))
        self.data.extend(a.tobytes())

    def small(self, name: str, a: np.ndarray) -> None:
        """In 8 bits: a number is its byte times the step of its row."""
        step = np.abs(a).max(1) / 127
        step[step == 0] = 1
        self.full(name, np.rint(a / step[:, None]).astype(np.int8))
        self.full(name + ".step", step.astype(np.float32))

    def write(self, path: Path, head: dict) -> None:
        text = json.dumps({**head, "tensors": self.tables}, separators=(",", ":")).encode()
        start = b"HTPDNN1\n" + struct.pack("<I", len(text)) + text
        path.write_bytes(start + bytes(-len(start) % ALIGN) + bytes(self.data))


def add_judge(file: File, name: str, judge: Judge) -> dict:
    w = {k: v.numpy().astype(np.float32) for k, v in judge.state_dict().items()}
    file.small(f"{name}.words", w["words.weight"])
    file.full(f"{name}.places", w["places.weight"][:PLACES])
    file.full(f"{name}.parts", w["parts.weight"])
    file.full(f"{name}.norm.w", w["norm.weight"])
    file.full(f"{name}.norm.b", w["norm.bias"])
    for i in range(judge.sizes["layers"]):
        for part in ("q", "k", "v", "o", "f1", "f2"):
            file.small(f"{name}.{i}.{part}", w[f"layers.{i}.{part}.weight"])
            file.full(f"{name}.{i}.{part}.b", w[f"layers.{i}.{part}.bias"])
        for part in ("n1", "n2"):
            file.full(f"{name}.{i}.{part}.w", w[f"layers.{i}.{part}.weight"])
            file.full(f"{name}.{i}.{part}.b", w[f"layers.{i}.{part}.bias"])
    for part in ("pool", "out"):
        file.full(f"{name}.{part}", w[f"{part}.weight"])
        file.full(f"{name}.{part}.b", w[f"{part}.bias"])
    return dict(name=name, **{k: judge.sizes[k] for k in ("layers", "width", "heads", "inner")}, keep=0)


def names(pieces: WordPieces) -> np.ndarray:
    by_number = sorted(pieces.number, key=pieces.number.__getitem__)
    return np.frombuffer("\n".join(by_number).encode(), np.uint8)


def pack(path: Path, finder: np.ndarray, judge: Judge, *, read: int, unsure_below: float, gap: float, info: str) -> None:
    file = File()
    head = add_judge(file, "judge1", judge)
    file.full("judge.vocab", names(WordPieces.of_judge(JUDGE)))
    file.small("finder.words", finder.astype(np.float32))
    file.full("finder.vocab", names(WordPieces.of_finder(FINDER)))
    file.write(path, dict(format=1, info=info, judges=[head], places=PLACES, q_max=MOST_OF_QUESTION, n_max=MOST,
                          finder=dict(width=finder.shape[1]), read=read, unsure_below=unsure_below, gap=gap))


def main() -> None:
    a = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    a.add_argument("--judge", type=Path, required=True)
    a.add_argument("--start-share", type=float, default=0, help="of the free network that the training started from")
    a.add_argument("--out", type=Path, required=True)
    a.add_argument("--read", type=int, default=100, help="how many candidates the judge reads")
    a.add_argument("--unsure-below", type=float, required=True, help="a best score below it: the document may not answer")
    a.add_argument("--gap", type=float, default=5, help="a passage this far below the best one is left out")
    a.add_argument("--info", default="HTPD search network")
    args = a.parse_args()
    judge = Judge.open(args.judge)
    if args.start_share:
        judge = judge.with_share_of(Judge.open(JUDGE), args.start_share)
    pack(args.out, finder_table(), judge, read=args.read, unsure_below=args.unsure_below, gap=args.gap, info=args.info)
    print(args.out, f"{args.out.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
