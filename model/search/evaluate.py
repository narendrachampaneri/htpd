"""Measures `htpd ask` itself: does the text that it hands out hold the answer?

    python -m model.search.evaluate QUESTIONS.jsonl ... --docs DIR [--tokens 300 700 1500] [--out report.json]

A line of the questions: `doc`, `q`, `a` (the words of the document that hold the answer), perhaps `a2` (the second half
of an answer that stands in two places), `answerable`, `style`; or the form of eval/questions/. An answer counts only when
all of its words stand in the text word for word, so the numbers are a lower limit: another passage may answer as well.

`--system` names what is measured:

* `ask`: the program;
* `reader`: the older reader in Python;
* `chunks`: the usual way, pieces of `--size` words and signs, found by their words (BM25);
* `vectors`: the usual way with a neural network, the same pieces found by BAAI/bge-small-en-v1.5. This one needs PyTorch
  and transformers; for the others the Python standard library is enough.

`--name NAME` keeps the numbers in results.json under this name and writes the tables of README.md and of the model card
again, so nobody types a number.
"""

from __future__ import annotations

import argparse
import functools
import json
import math
import re
import subprocess
import sys
import time
from collections import defaultdict
from collections.abc import Iterable
from pathlib import Path

HERE, ROOT = Path(__file__).resolve().parent, Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "reader"))

from eval.questions import norm                                      # noqa: E402
from htpd_reader import open_bundle                                  # noqa: E402
from htpd_reader.tokens import count_tokens                          # noqa: E402


def read(files: Iterable[Path]) -> list[dict]:
    """The questions, also those of eval/questions/ and model/train_questions/ (eval/questions.py), which have other names."""
    questions = [json.loads(line) for file in files for line in open(file, encoding="utf-8")]
    for i, q in enumerate(questions):
        if "question" in q:
            answers = [q["answer"]] if isinstance(q["answer"], str) else q["answer"]
            questions[i] = dict(doc=q["bundle"], q=q["question"], **dict(zip(("a", "a2"), answers, strict=False)), answerable=q["kind"] != 4)
    return questions


def answers_of(question: dict) -> list[str]:
    return [norm(question[k]) for k in ("a", "a2") if question.get(k)]


def holds(text: str, question: dict) -> bool:
    text = norm(text)
    return all(a in text for a in answers_of(question))


def ask(file: Path, questions: list[str], tokens: int, program: str, options: list[str]) -> list[dict]:
    """The answers of the program: for each question the parts of text, and whether it is unsure."""
    done = subprocess.run([program, "ask", str(file), "--json", "--tokens", str(tokens), *options, "--", *questions],
                          capture_output=True, text=True, check=True)
    return [dict(parts=[p["text"] for p in a["passages"]], unsure=a["unsure"]) for a in json.loads(done.stdout)["answers"]]


def reader(file: Path, questions: list[str], tokens: int) -> list[dict]:
    """The reader in Python hands out whole sections, at most `tokens`."""
    from htpd_reader.ask import Asker

    asker = Asker(open_bundle(str(file)), budget=tokens)
    found = [asker.ask(q) for q in questions]
    return [dict(parts=[] if r.not_found else [r.pack.text], unsure=r.not_found) for r in found]


def pieces_of(file: Path, size: int) -> list[str]:
    """The document cut the usual way: lines together, titles too, up to `size` words and signs."""
    pieces: list[str] = []
    lines: list[str] = []
    n = 0
    for section in open_bundle(str(file)).sections:
        for line in [section.title, *[line for b in section.blocks if b.kind != "figure" for line in b.text.split("\n")]]:
            k = count_tokens(line)
            if lines and n + k > size:
                pieces.append("\n".join(lines))
                lines, n = [], 0
            lines.append(line)
            n += k
    pieces.append("\n".join(lines))
    return pieces


def best_of(pieces: list[str], order: Iterable[int], tokens: int) -> dict:
    """The best pieces, up to `tokens`; the first one always."""
    got, n = [], 0
    for i in order:
        k = count_tokens(pieces[i])
        if got and n + k > tokens:
            break
        got.append(pieces[i])
        n += k
    return dict(parts=got, unsure=False)


def chunks(file: Path, questions: list[str], tokens: int, size: int = 500) -> list[dict]:
    from .word_search import WordSearch, stems

    pieces = pieces_of(file, size)
    search = WordSearch([stems(p) for p in pieces])
    return [best_of(pieces, search.rank(stems(q)), tokens) for q in questions]


@functools.cache
def _pieces_in_vectors(file: Path, size: int) -> tuple:
    pieces = pieces_of(file, size)
    return pieces, in_vectors(pieces)


def vectors(file: Path, questions: list[str], tokens: int, size: int = 500) -> list[dict]:
    pieces, of_pieces = _pieces_in_vectors(file, size)
    # the words before a question are those that the makers of the network ask for
    of_questions = in_vectors(["Represent this sentence for searching relevant passages: " + q for q in questions])
    return [best_of(pieces, line.argsort(descending=True).tolist(), tokens) for line in of_questions @ of_pieces.T]


def in_vectors(texts: list[str], at_once: int = 32):
    import torch

    cutter, network = _vector_network()
    order = sorted(range(len(texts)), key=lambda i: len(texts[i]))
    out = [None] * len(texts)
    with torch.inference_mode(), torch.autocast("cpu", torch.bfloat16):
        for at in range(0, len(order), at_once):
            some = order[at:at + at_once]
            got = network(**cutter([texts[i] for i in some], padding=True, truncation=True, max_length=512, return_tensors="pt"))
            for i, v in zip(some, torch.nn.functional.normalize(got.last_hidden_state[:, 0].float(), dim=1)):
                out[i] = v
    return torch.stack(out)


@functools.cache
def _vector_network():
    from transformers import AutoModel, AutoTokenizer

    name, version = "BAAI/bge-small-en-v1.5", "5c38ec7c405ec4b44b94cc5a9bb96e735b38267a"
    return AutoTokenizer.from_pretrained(name, revision=version), AutoModel.from_pretrained(name, revision=version).eval()


def interval(share: float, n: int) -> float:
    """Half of the range that holds the true share with 95 %, for n questions."""
    return 1.96 * math.sqrt(share * (1 - share) / n) if n else 0.0


def measure(questions: list[dict], docs: Path, tokens: int, answer) -> dict:
    by_doc: dict[str, list[dict]] = defaultdict(list)
    for q in questions:
        by_doc[q["doc"]].append(q)
    counts: dict[str, list[float]] = defaultdict(list)
    start = time.time()
    for doc, asked in by_doc.items():
        for q, a in zip(asked, answer(docs / f"{doc}.htpd", [q["q"] for q in asked], tokens), strict=True):
            if not q["answerable"]:
                counts["unsure, rightly"].append(a["unsure"])
                continue
            text = "\n".join(a["parts"])
            counts["answer in the text"].append(holds(text, q))
            counts[f"answer in the text, {q.get('style', 'all')}"].append(holds(text, q))
            counts["answer in the first part"].append(holds("\n".join(a["parts"][:1]), q))
            counts["unsure, wrongly"].append(a["unsure"])
            counts["tokens"].append(count_tokens(text))
    out = {k: sum(v) / len(v) for k, v in sorted(counts.items())}
    n = len(counts["answer in the text"])
    return {**out, "plus or minus": interval(out["answer in the text"], n), "questions": n, "without an answer": len(counts["unsure, rightly"]),
            "documents": len(by_doc), "seconds for a question": (time.time() - start) / len(questions)}


RESULTS, PAGES = HERE / "results.json", (HERE / "README.md", ROOT / "README.md")
WAYS = {"ask": "**`htpd ask`**", "vectors": "Pieces of {size} words, found by a neural network (bge-small-en-v1.5)",
        "chunks": "Pieces of {size} words, found by their words (BM25)", "reader": "Whole sections, found by the older reader in Python"}
TABLE = re.compile(r"(<!-- numbers(?P<short>, short)?: (?P<name>[^,]+), (?P<what>.+) -->\n)[^\0]*?(?P<end><!-- numbers: end -->)")


def keep(name: str, new: list[dict], results: Path = RESULTS, pages: Iterable[Path] = PAGES) -> None:
    """Puts new numbers into results.json, in the place of older ones of the same kind, and writes all tables again."""
    kind = lambda r: (list(WAYS).index(r["system"]), r.get("size", 0), r["limit"])   # noqa: E731
    known = json.loads(results.read_text(encoding="utf-8")) if results.exists() else {}
    known[name] = sorted(({kind(r): r for r in [*known.get(name, []), *new]}).values(), key=kind)
    results.write_text(json.dumps(known, indent=1) + "\n", encoding="utf-8")
    for page in pages:
        write = lambda m: m[1] + table(known.get(m["name"], []), m["what"], m["short"] is not None) + m["end"]   # noqa: E731
        page.write_text(TABLE.sub(write, page.read_text(encoding="utf-8")), encoding="utf-8")


def table(results: list[dict], what: str, short: bool = False) -> str:
    if not results:
        raise SystemExit("a page wants a table for which there are no numbers")
    if short:   # each other way with the size that suits it best, and without our own older reader
        shares: dict[tuple, float] = defaultdict(float)
        for r in results:
            shares[r["system"], r.get("size")] += r[what]
        best = {system: max((sum_, size) for (s, size), sum_ in shares.items() if s == system)[1] for system, _ in shares}
        results = [r for r in results if r["system"] != "reader" and r.get("size") == best[r["system"]]]
    limits = sorted({r["limit"] for r in results})
    rows: dict[str, dict[int, str]] = defaultdict(dict)
    for r in results:
        share = f"{r[what] * 100:.1f} %"
        rows[WAYS[r["system"]].format(size=r.get("size"))][r["limit"]] = f"**{share}**" if r["system"] == "ask" else share
    lines = ["| What the AI gets, at most | " + " | ".join(f"{t:,} tokens" for t in limits) + " |", "|---|" + "---:|" * len(limits)]
    lines += [f"| {way} | " + " | ".join(row.get(t, "-") for t in limits) + " |" for way, row in rows.items()]
    return "\n".join(lines) + "\n"


def main() -> None:
    a = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    a.add_argument("questions", type=Path, nargs="+")
    a.add_argument("--docs", type=Path, required=True, help="the documents, DOC.htpd")
    a.add_argument("--tokens", type=int, nargs="+", default=[1000])
    a.add_argument("--system", nargs="+", default=["ask"], choices=["ask", "reader", "chunks", "vectors"])
    a.add_argument("--size", type=int, default=500, help="of the pieces of `chunks` and `vectors`")
    a.add_argument("--program", default=str(ROOT / "build" / "htpd"))
    a.add_argument("--model", help="another search network than the one in the program")
    a.add_argument("--out", type=Path, help="a file for the numbers")
    a.add_argument("--name", help="keep the numbers under this name, for the pages")
    args = a.parse_args()
    questions = read(args.questions)
    options = ["--model", args.model] if args.model else []
    ways = {"ask": lambda f, q, t: ask(f, q, t, args.program, options), "reader": reader,
            "chunks": lambda f, q, t: chunks(f, q, t, args.size), "vectors": lambda f, q, t: vectors(f, q, t, args.size)}
    report = []
    for name in args.system:
        for tokens in args.tokens:
            size = {"size": args.size} if name in ("chunks", "vectors") else {}
            result = dict(system=name, limit=tokens, **size, **measure(questions, args.docs, tokens, ways[name]))
            report.append(result)
            print(f"{name:7} {tokens:5} tokens: answer in the text {result['answer in the text']:.3f} (+-{result['plus or minus']:.3f}), "
                  f"in the first part {result['answer in the first part']:.3f}, {result['tokens']:.0f} tokens, "
                  f"unsure wrongly {result['unsure, wrongly']:.3f}, rightly {result.get('unsure, rightly', 0):.3f}, "
                  f"{result['seconds for a question']:.2f} s", flush=True)
    if args.out:
        args.out.write_text(json.dumps(report, indent=1) + "\n")
    if args.name:
        keep(args.name, report)


if __name__ == "__main__":
    main()
