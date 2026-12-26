#!/usr/bin/env python3
"""A test with Claude itself: the same questions about a PDF, once with its whole text and once with what `htpd ask` finds.

    python3 tests/bench/claude_test.py manual.pdf questions.jsonl     asks Claude (this costs money), keeps its answers
    python3 tests/bench/claude_test.py --report                       only writes the tables again

It needs Claude Code (`claude`), signed in, and pdftotext. Each way is one chat without tools: the text, then all of the
questions. The answers go to claude-test.json, each beside the answer that the questions file holds. There somebody sets
`right` to true or false for each of them; the table counts only what is true. It goes into docs/BENCHMARK.md and README.md.

A line of the questions file is JSON: `id`, `question`, `answer` (nothing or `kind` 4: the document does not answer it).
"""

from __future__ import annotations

import argparse
import datetime
import json
import os
import re
import subprocess
import tempfile
import time
from pathlib import Path

import compare_tools

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
NUMBERS = HERE / "claude-test.json"
PAGES = ROOT / "README.md", ROOT / "docs" / "BENCHMARK.md"
TABLE = re.compile(r"(<!-- made by tests/bench/claude_test.py: begin -->\n)[^\0]*?(<!-- made by tests/bench/claude_test.py: end -->)")
WAYS = {"text": "Whole PDF as plain text", "md": "Whole PDF, `htpd convert --md`", "ask": "**`htpd ask`**"}
RULES = """Answer the {n} questions below from one document only: the text in this message. Use nothing from your memory. If the \
text does not hold the answer, write: Not in the document.

Write exactly one line for each question, and nothing else:
number | short answer with the exact values, units and names | page(s)

Questions:
"""


def texts(pdf: Path, questions: list[str], htpd: str) -> dict[str, str]:
    run = lambda *command: subprocess.run(command, capture_output=True, text=True, check=True).stdout   # noqa: E731
    with tempfile.TemporaryDirectory() as folder:
        run(htpd, "convert", str(pdf), "--md", "-o", f"{folder}/m.md", "--quiet")
        return {"text": run("pdftotext", str(pdf), "-"), "md": Path(folder, "m.md").read_text(encoding="utf-8"),
                "ask": run(htpd, "ask", str(pdf), *questions)}


def ask_claude(model: str, text: str, questions: list[str]) -> dict:
    message = f"<document>\n{text}\n</document>\n\n" + RULES.format(n=len(questions)) + "\n".join(f"{i}. {q}" for i, q in enumerate(questions, 1))
    with tempfile.TemporaryDirectory() as empty:
        done = subprocess.run(["claude", "-p", "--model", model, "--tools", "", "--setting-sources", "", "--strict-mcp-config",
                               "--system-prompt", "You answer questions about a document.", "--output-format", "json"],
                              input=message, capture_output=True, text=True, check=True, cwd=empty)
    result = json.loads(done.stdout)
    usage = result["usage"]
    lines = dict(re.findall(r"^\s*(\d+)\s*\|\s*(.+)$", result["result"], re.M))
    return dict(tokens=sum(usage[k] for k in ("input_tokens", "cache_creation_input_tokens", "cache_read_input_tokens")),
                answers=[lines.get(str(i), "") for i in range(1, len(questions) + 1)])


def seconds(pdf: Path, questions: list[str], htpd: str) -> tuple[float, float]:
    """For the first question about a new PDF, and for the others: the middle one of all."""
    times = []
    with tempfile.TemporaryDirectory() as cache:
        for question in questions:
            start = time.perf_counter()
            subprocess.run([htpd, "ask", str(pdf), question], capture_output=True, check=True, env={**os.environ, "XDG_CACHE_HOME": cache})
            times.append(time.perf_counter() - start)
    return times[0], sorted(times[1:])[len(times) // 2 - 1]


def run(pdf: Path, file: Path, model: str, htpd: str) -> dict:
    asked = [json.loads(line) for line in file.read_text(encoding="utf-8").splitlines() if line.strip()]
    questions = [q["question"] for q in asked]
    keys = ["Not in the document" if q.get("kind") == 4 or not q.get("answer") else q["answer"] for q in asked]
    info = subprocess.run(["pdfinfo", str(pdf)], capture_output=True, text=True, check=True).stdout
    first, other = seconds(pdf, questions, htpd)
    data = dict(pdf=pdf.name, pages=int(re.search(r"^Pages:\s+(\d+)", info, re.M)[1]), model=model, date=datetime.date.today().isoformat(),
                machine=compare_tools.machine(),
                seconds_first=round(first, 2), seconds=round(other, 2), ways={})
    for way, text in texts(pdf, questions, htpd).items():
        got = ask_claude(model, text, questions)
        data["ways"][way] = dict(tokens=got["tokens"], answers=[
            dict(id=q["id"], question=q["question"], key=key, answer=answer, right=None)
            for q, key, answer in zip(asked, keys, got["answers"], strict=True)])
    return data


def table(d: dict) -> str:
    n = len(d["ways"]["ask"]["answers"])
    rows = [(WAYS[w], way["tokens"] / (n if w == "ask" else 1), sum(a["right"] is True for a in way["answers"])) for w, way in d["ways"].items()]
    return "\n".join([f"| What Claude gets for one question about a manual of {d['pages']} pages | Tokens | Right answers |", "|---|---:|---:|",
                      *(f"| {name} | {tokens:,.0f} | {right} of {n} |" for name, tokens, right in rows), "",
                      f"`htpd ask` needs {d['seconds_first']:.1f} s for the first question about this PDF and {d['seconds']:.1f} s for each "
                      f"question after it, on {d['machine']}."]) + "\n"


def write(d: dict, pages=PAGES) -> None:
    for page in pages:
        text = page.read_text(encoding="utf-8")
        page.write_text(TABLE.sub(lambda m: m[1] + "\n" + table(d) + "\n" + m[2], text), encoding="utf-8")


def main() -> None:
    a = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    a.add_argument("pdf", type=Path, nargs="?")
    a.add_argument("questions", type=Path, nargs="?")
    a.add_argument("--report", action="store_true", help="only write the tables again")
    a.add_argument("--model", default="opus", help="as Claude Code names it")
    a.add_argument("--htpd", default=str(ROOT / "build" / "htpd"))
    args = a.parse_args()
    if not args.report:
        if args.questions is None:
            a.error("a PDF and a file with questions, or --report")
        NUMBERS.write_text(json.dumps(run(args.pdf, args.questions, args.model, args.htpd), indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
        print(f"The answers are in {NUMBERS}. Set `right` for each of them, then: --report")
        return
    write(json.loads(NUMBERS.read_text(encoding="utf-8")))


if __name__ == "__main__":
    main()
