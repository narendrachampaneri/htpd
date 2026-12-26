#!/usr/bin/env python3
"""Creates small_network.bin: a search network with random numbers, small enough for the repository.

NOT part of the HTPD build. The file is already here, and the scores that this script prints stand in
tests/test_ask.cpp. They are computed here in plain numpy, with 64 bits, so that the sums of the program are compared
with others than its own. Run it only to change the file (it needs numpy):

    python3 tests/data/make_small_network.py
"""
import json
import math
import struct
from pathlib import Path

import numpy as np

PIECES = ["[PAD]", "[UNK]", "[CLS]", "[SEP]", *".,:|?-()_", *"abcdefghijklmnopqrstuvwxyz0123456789", "##s", "##ing", "##ed", "##er", "##l",
          "##o", "##tro", "##con", "##1", "##2", "the", "is", "board", "reset", "volt", "dm", "how", "hot", "it", "get", "may", "power",
          "temperature", "\u00b0", "\u4e2d", "\u0439", "work"]
FINDER = ["[UNK]", "board", "reset", "volt", "hot", "temperature", "power", "##s", "?", "not-in-the-judges-list"]
PLACES, Q_MAX, N_MAX = 24, 6, 20
JUDGES = [dict(name="judge1", layers=1, width=8, heads=2, inner=12, keep=2), dict(name="judge2", layers=3, width=20, heads=4, inner=37, keep=0)]
PAIRS = [("how hot may it get?", ["temperature | 85 \u00b0 c", "the board is work", "", "reset the volt"]),
         ("a very long question that goes on and on", ["power " * 30, "the board is work"])]
rng = np.random.default_rng(7)
tables, blob = [], bytearray()


def put(name, a):
    while len(blob) % 64:
        blob.append(0)
    kind = {"int8": "i8", "float32": "f32", "uint8": "u8"}[a.dtype.name]
    tables.append(dict(name=name, type=kind, shape=list(a.shape), at=len(blob)))
    blob.extend(a.tobytes())
    return a.astype(np.float64) if kind == "f32" else a


def small(name, rows, columns, size=1.0):
    """A table in 8 bits with a step for each row; returns the numbers it stands for."""
    a = put(name, rng.integers(-127, 128, (rows, columns)).astype(np.int8))
    step = put(name + ".step", (rng.uniform(0.5, 1.5, rows) * size / 127).astype(np.float32))
    return a.astype(np.float64) * step[:, None]


def full(name, *shape, size=0.3, base=0.0):
    return put(name, (base + size * rng.standard_normal(shape)).astype(np.float32))


def make(j, outputs):
    n, w = j["name"], j["width"]
    m = dict(words=small(n + ".words", len(PIECES), w), places=full(n + ".places", PLACES, w), parts=full(n + ".parts", 2, w),
             norm=(full(n + ".norm.w", w, base=1.0), full(n + ".norm.b", w)), layers=[])
    for i in range(j["layers"]):
        size = 1.6 / math.sqrt(w)
        layer = {a: (small(f"{n}.{i}.{a}", o, k, size), full(f"{n}.{i}.{a}.b", o))
                 for a, o, k in (("q", w, w), ("k", w, w), ("v", w, w), ("o", w, w), ("f1", j["inner"], w), ("f2", w, j["inner"]))}
        for a in ("n1", "n2"):
            layer[a] = (full(f"{n}.{i}.{a}.w", w, base=1.0), full(f"{n}.{i}.{a}.b", w))
        m["layers"].append(layer)
    m["pool"] = (full(n + ".pool", w, w), full(n + ".pool.b", w))
    m["out"] = (full(n + ".out", outputs, w, size=1.5), full(n + ".out.b", outputs))
    return m


def norm(x, wb):
    x = x - x.mean(-1, keepdims=True)
    return x / np.sqrt((x * x).mean(-1, keepdims=True) + 1e-12) * wb[0] + wb[1]


def score(j, m, question, passage):
    ids = [2, *question[:Q_MAX], 3]
    parts = [0] * len(ids)
    rest = [*passage[:N_MAX - len(ids) - 1], 3]
    ids, parts = ids + rest, parts + [1] * len(rest)
    x = norm(m["words"][ids] + m["places"][:len(ids)] + m["parts"][parts], m["norm"])
    line = lambda name, y, layer: y @ layer[name][0].T + layer[name][1]   # noqa: E731
    for layer in m["layers"]:
        heads = lambda name: line(name, x, layer).reshape(len(ids), j["heads"], -1).transpose(1, 0, 2)   # noqa: E731
        q, k, v = heads("q"), heads("k"), heads("v")
        s = q @ k.transpose(0, 2, 1) / math.sqrt(q.shape[-1])
        s = np.exp(s - s.max(-1, keepdims=True))
        y = (s / s.sum(-1, keepdims=True) @ v).transpose(1, 0, 2).reshape(len(ids), -1)
        x = norm(x + line("o", y, layer), layer["n1"])
        y = line("f1", x, layer)
        y = y * 0.5 * (1 + np.vectorize(math.erf)(y / math.sqrt(2)))
        x = norm(x + line("f2", y, layer), layer["n2"])
    y = m["out"][0] @ np.tanh(m["pool"][0] @ x[0] + m["pool"][1]) + m["out"][1]
    return y[1] - y[0] if len(y) == 2 else y[0]


def cut(text):
    """The word pieces of these simple texts."""
    out = []
    for word in "".join(c if c.isalnum() else f" {c} " for c in text).split():
        at = 0
        begun = len(out)
        while at < len(word):
            end = next((e for e in range(len(word), at, -1) if ("##" if at else "") + word[at:e] in PIECES), None)
            if end is None:
                out[begun:] = [1]
                break
            out.append(PIECES.index(("##" if at else "") + word[at:end]))
            at = end
    return out


def main():
    models = [(j, make(j, outputs)) for j, outputs in zip(JUDGES, (1, 2))]
    put("judge.vocab", np.frombuffer("\n".join(PIECES).encode(), np.uint8))
    finder = small("finder.words", len(FINDER), 6)
    put("finder.vocab", np.frombuffer("\n".join(FINDER).encode(), np.uint8))
    head = json.dumps(dict(format=1, info="a small one with random numbers, for the tests", judges=JUDGES, places=PLACES, q_max=Q_MAX, n_max=N_MAX,
                           finder=dict(width=6), unsure_below=-3.5, gap=2.5, tensors=tables), separators=(",", ":")).encode()
    start = b"HTPDNN1\n" + struct.pack("<I", len(head)) + head
    path = Path(__file__).resolve().parent / "small_network.bin"
    path.write_bytes(start + b"\0" * (-len(start) % 64) + bytes(blob))
    print(path, path.stat().st_size, "bytes")
    for question, passages in PAIRS:
        for j, m in models:
            print(j["name"], question, [round(float(score(j, m, cut(question), cut(p))), 5) for p in passages])

    def meaning(text):
        v = sum((finder[FINDER.index(PIECES[i])] for i in cut(text) if PIECES[i] in FINDER and i != 1), np.zeros(6))
        return v / np.linalg.norm(v)
    print("meaning", np.round(meaning("hot boards?"), 5).tolist(), "likeness", round(float(meaning("hot boards?") @ meaning("reset the volt")), 5))


if __name__ == "__main__":
    main()
