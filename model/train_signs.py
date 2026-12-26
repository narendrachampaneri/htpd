"""Trains the small network that tells which character a picture shows (include/htpd/signs.hpp). Needs numpy, and
reportlab for the fonts; no GPU.

    make build/cut_signs
    python -m model.train_signs --fonts DIR     downloads the articles of signs.list, trains, writes src/signs_net.cpp
    make build/cut_signs                        ... which now holds the new network
    python -m model.train_signs --check         what the converter makes of the articles that it did not learn from

The network has two layers of windows over the picture and two that weigh all of it (`Net`). It learns twice. The
signs of formulas are often missing among the examples: the XML of a formula runs in another order than the page, so
the text around a sign does not agree. The second time it also learns from signs that the PDF names, that the article
has, and that the first network does not find unlikely (`examples`).
"""

from __future__ import annotations

import argparse
import base64
import re
import sys
import time
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np

from .signs_data import ROOT, SAME, STANDS_FOR, Shape, read_articles, read_fonts

HEADER = ROOT / "include" / "htpd" / "signs.hpp"
OUT = ROOT / "src" / "signs_net.cpp"
DATA = ROOT / "model" / "data" / "signs"

SIDE = 24                       # of a picture
WINDOWS = ((5, 12), (3, 24))    # the first two layers: size of the window, numbers for each place
INNER = 96                      # numbers of the third layer
ROUNDS, BATCH, SPEED = 9, 128, 2e-3
PER_FONT, PER_CHARACTER = 6, 2500   # pictures at most: a font with many must not decide alone
OTHER = ""                      # the last class: any character that is not one of the others

# What a font with codes of one byte can say.
ONE_BYTE = {bytes([b]).decode(encoding, "ignore") for encoding in ("cp1252", "mac_roman") for b in range(33, 256)} - {""}


def signs() -> set[str]:
    """The signs that the converter may write."""
    return set(re.search(r'kSigns =\s*U"(.*?)";', HEADER.read_text(encoding="utf-8")).group(1))


def one(c: str) -> str:
    return STANDS_FOR.get(c, c)


# --------------------------------------------------------------------------
# the network


def windows(x: np.ndarray, size: int) -> np.ndarray:
    """What a window of `size` x `size` shows around every second place: (pictures, places, numbers)."""
    pad = size // 2
    x = np.pad(x, ((0, 0), (pad, pad), (pad, pad), (0, 0)))
    x = np.lib.stride_tricks.sliding_window_view(x, (size, size), (1, 2))[:, ::2, ::2]
    n, rows, columns, depth = x.shape[:4]
    return x.transpose(0, 1, 2, 4, 5, 3).reshape(n, rows * columns, size * size * depth)


def softmax(x: np.ndarray) -> np.ndarray:
    x = np.exp(x - x.max(axis=1, keepdims=True))
    return x / x.sum(axis=1, keepdims=True)


class Net:
    """layers: for each of the four the weights and the numbers that are always added."""

    def __init__(self, classes: list[str], rng: np.random.Generator) -> None:
        self.classes = classes
        (a, first), (b, second) = WINDOWS
        places = (SIDE // 4) ** 2
        sizes = ((a * a, first), (b * b * first, second), (places * second, INNER), (INNER, len(classes)))
        self.layers = [[(rng.standard_normal(s) * np.sqrt(2 / s[0])).astype(np.float32), np.zeros(s[1], np.float32)]
                       for s in sizes]

    def forward(self, pictures: np.ndarray) -> list[np.ndarray]:
        """What goes into each layer, and at the end how likely each class is."""
        n = len(pictures)
        x = windows(pictures.reshape(n, SIDE, SIDE, 1), WINDOWS[0][0])
        steps = [x]
        x = np.maximum(x @ self.layers[0][0] + self.layers[0][1], 0)
        x = windows(x.reshape(n, SIDE // 2, SIDE // 2, -1), WINDOWS[1][0])
        steps.append(x)
        x = np.maximum(x @ self.layers[1][0] + self.layers[1][1], 0).reshape(n, -1)
        steps.append(x)
        x = np.maximum(x @ self.layers[2][0] + self.layers[2][1], 0)
        steps.append(x)
        return [*steps, softmax(x @ self.layers[3][0] + self.layers[3][1])]

    def likely(self, pictures: np.ndarray) -> np.ndarray:
        parts = [self.forward(pictures[i:i + 2048].astype(np.float32) / 255)[-1] for i in range(0, len(pictures), 2048)]
        return np.concatenate(parts) if parts else np.zeros((0, len(self.classes)), np.float32)

    def slopes(self, pictures: np.ndarray, wanted: np.ndarray, weight: np.ndarray) -> list[np.ndarray]:
        """How each weight changes the loss, the logarithm of how likely the wanted classes are."""
        first, second, third, last, p = self.forward(pictures)
        n = len(pictures)
        flat = lambda x: x.reshape(-1, x.shape[-1])
        d = (p - wanted) * weight[:, None] / n
        found = [last.T @ d, d.sum(axis=0)]
        d = (d @ self.layers[3][0].T) * (last > 0)
        found = [third.T @ d, d.sum(axis=0), *found]
        d = ((d @ self.layers[2][0].T) * (third > 0)).reshape(-1, WINDOWS[1][1])
        found = [flat(second).T @ d, d.sum(axis=0), *found]
        # Back through the windows: what each place of the first layer was used for, all together.
        size, depth, side = WINDOWS[1][0], WINDOWS[0][1], SIDE // 2
        d = (d @ self.layers[1][0].T).reshape(n, side // 2, side // 2, size, size, depth)
        places = np.zeros((n, side + size - 1, side + size - 1, depth), d.dtype)
        for v in range(size):
            for u in range(size):
                places[:, v:v + side:2, u:u + side:2] += d[:, :, :, v, u]
        pad = size // 2
        used = first @ self.layers[0][0] + self.layers[0][1] > 0
        d = (places[:, pad:pad + side, pad:pad + side].reshape(used.shape) * used).reshape(-1, depth)
        return [flat(first).T @ d, d.sum(axis=0), *found]


def changed(pictures: np.ndarray, rng: np.random.Generator) -> np.ndarray:
    """The pictures a little larger or smaller, slanted, moved, thicker or thinner: as another font would draw them."""
    baseline, start = SIDE * 0.92 / 1.24, SIDE * 0.12 / 1.24
    row, column = np.mgrid[0:SIDE, 0:SIDE].astype(np.float32)
    x = (column - start) * rng.uniform(.93, 1.07) + start + (row - baseline) * rng.uniform(-.12, .12) + rng.uniform(-1.2, 1.2)
    y = (row - baseline) * rng.uniform(.93, 1.07) + baseline + rng.uniform(-1.2, 1.2)
    left, top = np.floor(x).astype(int), np.floor(y).astype(int)
    right_part, low_part = (x - left).astype(np.float32), (y - top).astype(np.float32)
    framed = np.pad(pictures, ((0, 0), (1, 2), (1, 2)))
    at = lambda r, c: framed[:, np.clip(r + 1, 0, SIDE + 2), np.clip(c + 1, 0, SIDE + 2)]
    upper = at(top, left) * (1 - right_part) + at(top, left + 1) * right_part
    lower = at(top + 1, left) * (1 - right_part) + at(top + 1, left + 1) * right_part
    return (upper * (1 - low_part) + lower * low_part) ** np.float32(np.exp(rng.uniform(-.5, .5)))


def train(pictures: np.ndarray, answers: np.ndarray, classes: list[str], seed: int = 0, rounds: int = ROUNDS) -> Net:
    """answers: for each picture the number of its class."""
    rng = np.random.default_rng(seed)
    net = Net(classes, rng)
    weight = np.clip(np.sqrt(400 / np.maximum(np.bincount(answers, minlength=len(classes)), 1)), .4, 4)[answers]
    values = [w for layer in net.layers for w in layer]
    means, squares = [np.zeros_like(w) for w in values], [np.zeros_like(w) for w in values]
    steps, step = rounds * (len(answers) // BATCH), 0
    for _ in range(rounds):
        order = rng.permutation(len(answers))
        for begin in range(0, len(order) - BATCH + 1, BATCH):
            chosen = order[begin:begin + BATCH]
            x = changed(pictures[chosen].astype(np.float32).reshape(-1, SIDE, SIDE) / 255, rng)
            wanted = np.full((BATCH, len(classes)), 0.02 / len(classes), np.float32)   # never quite sure
            wanted[np.arange(BATCH), answers[chosen]] += 0.98
            step += 1
            speed = SPEED * (1 - step / steps) + 1e-5
            for k, slope in enumerate(net.slopes(x, wanted, weight[chosen].astype(np.float32))):
                if k % 2 == 0:
                    slope = slope + 1e-4 * values[k]   # small weights are better ones
                means[k] = .9 * means[k] + .1 * slope
                squares[k] = .999 * squares[k] + .001 * slope * slope
                values[k] -= (speed / (1 - .9 ** step) * means[k] /
                              (np.sqrt(squares[k] / (1 - .999 ** step)) + 1e-7)).astype(np.float32)
    return net


# --------------------------------------------------------------------------
# what it learns from


def examples(articles: list[tuple[list[Shape], str]], fonts: list[list[Shape]], first: Net | None = None,
             seed: int = 0) -> tuple[np.ndarray, np.ndarray, list[str]]:
    """Pictures, the numbers of their classes, and the classes. With `first`, a network that has learned already, also
    the signs of formulas."""
    rng = np.random.default_rng(seed)
    known, one_byte = {one(c) for c in signs()}, {one(c) for c in ONE_BYTE}
    used = known | one_byte | {one(c) for _, text in articles for c in text}   # the others only make it doubt the signs
    pictures, seen_in, taken = defaultdict(list), defaultdict(set), Counter()
    for number, (shapes, text) in enumerate(articles):
        shapes = [s for s in shapes if s.picture is not None]
        likely = first.likely(np.array([s.picture for s in shapes])) if first and shapes else None
        in_text = {one(c) for c in text}
        for k in rng.permutation(len(shapes)):
            s = shapes[k]
            c = one(s.shown)
            if not c:
                c = one(s.code)
                if likely is None or c not in known & in_text or c not in first.classes:
                    continue
                if likely[k][first.classes.index(c)] < 0.3:
                    continue
            else:
                seen_in[c].add(number)
            face = s.font.split("+")[-1]   # without the tag of the subset
            taken[face, c] += 1
            if taken[face, c] <= PER_FONT:
                pictures[c].append(s.picture)
    for shapes in fonts:
        for s in shapes:
            c = one(s.shown)
            if s.picture is not None and c in used:
                pictures[c].append(s.picture)

    classes = sorted(c for c, found in pictures.items()
                     if len(seen_in[c]) >= 8 or c in known and len(found) >= 3 or c in one_byte and len(found) >= 30)
    x, y = [], []
    for c, found in pictures.items():
        chosen = rng.permutation(len(found))[:PER_CHARACTER]
        x += [found[k] for k in chosen]
        y += [classes.index(c) if c in classes else len(classes)] * len(chosen)
    return np.array(x), np.array(y), [*classes, OTHER]


# --------------------------------------------------------------------------
# into the converter, and what it makes of it


def literal(text: str) -> str:
    return 'U"' + "".join(f"\\{c}" if c in '"\\' else c if c not in "\u2126\u2329\u232a" else f"\\u{ord(c):04X}" for c in text) + '"'


def exported(net: Net) -> str:
    """The network as C++: a weight becomes one byte times a number that all weights of its layer share."""
    layers, stored = [], b""
    for weights, added in net.layers:
        scales = [float(np.abs(part).max()) / 127 or 1.0 for part in (weights, added)]
        layers.append(f"    {{{weights.shape[0]}, {weights.shape[1]}, {scales[0]:.9g}f, {scales[1]:.9g}f}},")
        for part, scale in zip((weights, added), scales):
            stored += np.round(part / scale).astype(np.int8).tobytes()
    text = base64.b64encode(stored + b"\0" * (-len(stored) % 3)).decode()
    characters = "".join(net.classes[:-1])
    return "\n".join([
        "// Made by model/train_signs.py: do not change it by hand.", '#include "signs_net.hpp"', "",
        "namespace htpd::signs::net {", "", "namespace {", "",
        "constexpr const char* kStored[] = {", *(f'    "{text[i:i + 116]}",' for i in range(0, len(text), 116)), "};", "",
        "constexpr std::u32string_view kSameGroups[] = {", *(f"    {literal(group)}," for group in SAME), "};", "",
        "}  // namespace", "",
        "const Layer kLayers[4] = {", *layers, "};", "const std::span<const char* const> kWeights = kStored;",
        "const std::u32string_view kCharacters =",
        "\n".join(f"    {literal(characters[i:i + 60])}" for i in range(0, len(characters), 60)) + ";",
        "const std::span<const std::u32string_view> kSame = kSameGroups;", "", "}  // namespace htpd::signs::net", ""])


def check(articles: list[tuple[list[Shape], str]]) -> str:
    """How the converter reads the signs of articles. Fonts with 20 characters or more are left out: it believes them."""
    has_code = lambda s: s.code != "" and not "\ue000" <= s.code <= "\uf8ff"   # a private code says nothing
    count = Counter()
    for shapes, _text in articles:
        codes = Counter(font for font, _code in {(s.font, s.code) for s in shapes if has_code(s)})
        for s in shapes:
            if s.picture is None or not s.shown or has_code(s) and codes[s.font] >= 20:
                continue
            kind = "no code" if not has_code(s) else "right code" if one(s.code) == one(s.shown) else "wrong code"
            if kind != "right code" and one(s.shown) not in {one(c) for c in signs()}:
                kind += ", no sign"
            count[kind, "left" if not s.sign else "right sign" if one(s.sign) == one(s.shown) else "WRONG SIGN"] += 1
    return "\n".join(f"{kind:20} {result:12} {n:7}" for (kind, result), n in sorted(count.items()))


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--fonts", type=Path, help="a folder with free TrueType fonts")
    ap.add_argument("--check", action="store_true", help="only check the converter")
    ap.add_argument("--data", type=Path, default=DATA, help="where the articles are kept")
    ap.add_argument("--out", type=Path, default=OUT)
    a = ap.parse_args(argv)
    if a.check:
        print(check(read_articles("check", a.data)))
        return 0
    if not a.fonts:
        ap.error("--fonts is needed for the training")
    import reportlab  # noqa: F401 - read_fonts needs it: better noticed now than after the download
    articles, fonts = read_articles("learn", a.data), read_fonts(a.fonts, a.data / "fonts")
    net = None
    for _ in range(2):
        start = time.time()
        pictures, answers, classes = examples(articles, fonts, net)
        net = train(pictures, answers, classes)
        print(f"learned {len(classes) - 1} characters from {len(pictures)} pictures in {time.time() - start:.0f} s", file=sys.stderr)
    a.out.write_text(exported(net), encoding="utf-8")
    print(f"wrote {a.out}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
