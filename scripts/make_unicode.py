#!/usr/bin/env python3
"""Writes src/unicode_tables.cpp: what is known about every character of Unicode.

NOT part of the build. The tables are already there; run this script only for a
newer version of Unicode (the one of the Python that runs it):

    python3 scripts/make_unicode.py

The search network of `htpd ask` was trained on text that Python cut into words,
so the C++ program must cut it in the very same way. The last number of the file
is a checksum over all characters; a test computes it again in C++.
"""
import sys
import unicodedata
from pathlib import Path

ALL = [c for c in range(0x110000) if not 0xD800 <= c < 0xE000]
HANGUL = range(0xAC00, 0xD7A4)   # their parts are computed


def nfd(c: int) -> list[int]:
    return [ord(x) for x in unicodedata.normalize("NFD", chr(c))]


def nfkd(c: int) -> list[int]:
    return [ord(x) for x in unicodedata.normalize("NFKD", chr(c))]


def ranges(test) -> list[tuple[int, int]]:
    out: list[tuple[int, int]] = []
    for c in ALL:
        if test(chr(c)):
            if out and out[-1][1] == c - 1:
                out[-1] = (out[-1][0], c)
            else:
                out.append((c, c))
    return out


def lower_runs() -> list[tuple[int, int, int, int]]:
    """(first, last, step, difference to the small letter). U+0130 has two small characters: unicode.cpp knows it."""
    out: list[list[int]] = []
    for c in ALL:
        small = chr(c).lower()
        if small == chr(c) or len(small) > 1:
            continue
        d = ord(small) - c
        if out and out[-1][3] == d and (step := c - out[-1][1]) <= 2 and (out[-1][2] == step or out[-1][0] == out[-1][1]):
            out[-1][1], out[-1][2] = c, step
        else:
            out.append([c, c, 1, d])
    return [tuple(x) for x in out]


def class_ranges() -> list[tuple[int, int, int]]:
    out: list[tuple[int, int, int]] = []
    for c in ALL:
        k = unicodedata.combining(chr(c))
        if k == 0:
            continue
        if out and out[-1][1] == c - 1 and out[-1][2] == k:
            out[-1] = (out[-1][0], c, k)
        else:
            out.append((c, c, k))
    return out


def pairs() -> list[tuple[int, int, int]]:
    """(first, second, the one character they make)."""
    out = []
    for c in ALL:
        parts = unicodedata.decomposition(chr(c)).split()
        if len(parts) == 2 and not parts[0].startswith("<"):
            a, b = int(parts[0], 16), int(parts[1], 16)
            if unicodedata.normalize("NFC", chr(a) + chr(b)) == chr(c):
                out.append((a, b, c))
    return sorted(out)


def checksum() -> int:
    """FNV-1a (64 bits) over what the functions of unicode.hpp say about every character."""
    h = 0xCBF29CE484222325
    for c in ALL:
        x = chr(c)
        kind = unicodedata.category(x)
        flags = (x.isalnum() or x == "_") | x.isspace() << 1 | (kind == "Mn") << 2 | (kind[0] == "P") << 3 | \
            (kind in ("Cc", "Cf")) << 4
        for v in [flags, *map(ord, x.lower()), *nfd(c), *map(ord, unicodedata.normalize("NFKC", x))]:
            h = (h ^ v) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
    return h


def block(kind: str, name: str, rows: list[str]) -> str:
    lines, line = [], "   "
    for r in rows:
        if len(line) + len(r) + 2 > 120:
            lines.append(line)
            line = "   "
        line += " " + r + ","
    return f"constexpr {kind} {name}[] = {{\n" + "\n".join([*lines, line]) + "\n};\n"


def main() -> None:
    plain = lambda rows: ["{" + ",".join(map(str, r)) + "}" for r in rows]   # noqa: E731
    pool: list[int] = []
    canonical, compatible = [], []
    for c in ALL:
        if c in HANGUL:
            continue
        a, k = nfd(c), nfkd(c)
        if a != [c]:
            canonical.append((c, len(pool)))
            pool += a
        if k != a:
            compatible.append((c, len(pool)))
            pool += k
    # Where the parts of a character end: where those of the next one begin, so both lists go through one order.
    starts = sorted(s for _, s in canonical + compatible) + [len(pool)]
    end = {s: e for s, e in zip(starts, starts[1:])}
    entry = lambda rows: ["{" + f"{c},{s},{end[s] - s}" + "}" for c, s in rows]   # noqa: E731

    # "Σ" is written "ς" at the end of a word. Two sets of characters say where a word ends; Python shows them.
    cased = ranges(lambda x: (x + "Σ").lower()[-1] == "ς")
    skipped = ranges(lambda x: ("A" + x + "Σ").lower()[-1] == "ς" and (x + "Σ").lower()[-1] != "ς")

    text = "// Made by scripts/make_unicode.py: do not change it by hand.\n"
    text += f"// Unicode {unicodedata.unidata_version}.\n"
    text += '#include "unicode_tables.hpp"\n\nnamespace htpd::unicode::tables {\n\nnamespace {\n\n'
    text += block("Range", "kWordData", plain(ranges(lambda x: x.isalnum() or x == "_")))
    text += block("Range", "kSpaceData", plain(ranges(str.isspace)))
    text += block("Range", "kMarkData", plain(ranges(lambda x: unicodedata.category(x) == "Mn")))
    text += block("Range", "kPunctuationData", plain(ranges(lambda x: unicodedata.category(x)[0] == "P")))
    text += block("Range", "kControlData", plain(ranges(lambda x: unicodedata.category(x) in ("Cc", "Cf"))))
    text += block("Range", "kCasedData", plain(cased))
    text += block("Range", "kSkippedData", plain(skipped))
    text += block("LowerRun", "kLowerData", plain(lower_runs()))
    text += block("ClassRange", "kClassData", plain(class_ranges()))
    text += block("Parts", "kCanonicalData", entry(canonical))
    text += block("Parts", "kCompatibleData", entry(compatible))
    text += block("char32_t", "kPoolData", [str(x) for x in pool])
    text += block("Pair", "kPairData", plain(pairs()))
    text += "\n}  // namespace\n\n"
    for kind, name in (("Range", "Word"), ("Range", "Space"), ("Range", "Mark"), ("Range", "Punctuation"),
                       ("Range", "Control"), ("Range", "Cased"), ("Range", "Skipped"), ("LowerRun", "Lower"),
                       ("ClassRange", "Class"), ("Parts", "Canonical"), ("Parts", "Compatible"), ("char32_t", "Pool"),
                       ("Pair", "Pair")):
        text += f"const std::span<const {kind}> k{name} = k{name}Data;\n"
    text += f"const std::uint64_t kChecksum = {checksum()}u;\n\n}}  // namespace htpd::unicode::tables\n"
    path = Path(__file__).resolve().parent.parent / "src" / "unicode_tables.cpp"
    path.write_text(text, encoding="utf-8")
    print(f"{path}: {len(text)} bytes, Unicode {unicodedata.unidata_version}, Python {sys.version.split()[0]}")


if __name__ == "__main__":
    main()
