#!/usr/bin/env python3
"""HTPD beside other free tools that make text of a PDF: the same articles, the same scorer, the same machine.

    python3 tests/bench/run_bench.py --fetch --set articles,articles-test    gets the articles (once)
    python3 tests/bench/compare_tools.py --install                           gets the other tools (once)
    python3 tests/bench/compare_tools.py --times                             converts, scores, writes the page
    python3 tests/bench/compare_tools.py --report                            only writes the tables again

1. Each tool converts every article in the way its own README shows, with its default settings, in a process of its
   own, one PDF after the other. After each PDF the output and a line in done.jsonl are kept in
   build/compare/<set>/<tool>/, so a run that was stopped goes on where it was.
2. text_score.py compares every output with the text of the publisher. It does not know which tool wrote it.
3. The numbers go to tests/bench/compare-tools.json, and from there into the tables of docs/BENCHMARK.md and README.md.

The other tools are no part of HTPD. Each lives in a virtual environment of its own in build/tools/ (--venvs), so that
none finds the libraries of another. A tool that is not installed is named and left out. Without --times the times are
not kept: they are only right when the machine does nothing else.
Of the articles of the set `articles-test` only sums are written: nobody should look into them (README.md).
"""

from __future__ import annotations

import argparse
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import time
from collections import Counter
from concurrent.futures import ProcessPoolExecutor
from dataclasses import dataclass
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "reader"))
import articles  # noqa: E402
import text_score  # noqa: E402
from htpd_reader.tokens import count_tokens  # noqa: E402

NUMBERS = HERE / "compare-tools.json"
PAGE, README = ROOT / "docs" / "BENCHMARK.md", ROOT / "README.md"
SETS = {"articles": "dev", "articles-test": "test"}
LIMIT = 1200     # seconds for one PDF; a tool that takes longer has failed on it

# ---------------------------------------------------------------------------------------------
# The tools


@dataclass(frozen=True)
class Tool:
    """A Python library (`package`, and `code` that defines convert(path) as the README of the tool shows it) or a
    program (`command`). Two tools with the same `engine` read the PDF with the same code and make the same mistakes."""
    name: str
    engine: str
    package: str = ""
    code: str = ""
    command: tuple[str, ...] = ()
    call: str = ""             # for the page
    no_ocr_of: str = ""        # the same tool with its OCR switched off: gives one row of the table

    @property
    def folder(self) -> str:
        """The folder of its virtual environment."""
        return self.package.split("[")[0]


def mupdf(call: str) -> str:
    return f"import pymupdf\ndef convert(path):\n    return {call}\n"


DOCLING = """from docling.datamodel.base_models import InputFormat
from docling.datamodel.pipeline_options import PdfPipelineOptions
from docling.document_converter import DocumentConverter, PdfFormatOption
converter = DocumentConverter({options})
def convert(path):
    return converter.convert(path).document.export_to_markdown()
"""
NO_OCR = "format_options={InputFormat.PDF: PdfFormatOption(pipeline_options=PdfPipelineOptions(do_ocr=False))}"
HTPD = ("{htpd}", "convert", "{pdf}", "--md", "-o", "{out}", "--force", "--quiet")
TOOLS = [
    Tool("pdftotext", "poppler", command=("pdftotext", "{pdf}", "{out}"), call="pdftotext file.pdf"),
    Tool("pypdf", "pypdf", "pypdf", "from pypdf import PdfReader\ndef convert(path):\n"
         "    return '\\f'.join(page.extract_text() for page in PdfReader(path).pages)\n",
         call="page.extract_text() of every page"),
    Tool("PyMuPDF", "mupdf", "pymupdf", mupdf("'\\f'.join(page.get_text() for page in pymupdf.open(path))"),
         call="page.get_text() of every page"),
    Tool("PyMuPDF4LLM", "mupdf", "pymupdf", mupdf("pymupdf.open(path).to_markdown()"),
         call='pymupdf.open("file.pdf").to_markdown()'),
    Tool("MarkItDown", "pdfminer", "markitdown[pdf]", "from markitdown import MarkItDown\nmd = MarkItDown()\n"
         "def convert(path):\n    return md.convert(path).markdown\n", call='MarkItDown().convert("file.pdf").markdown'),
    Tool("Docling", "docling-parse", "docling[rapidocr]", DOCLING.replace("{options}", ""),
         call='DocumentConverter().convert("file.pdf").document.export_to_markdown()'),
    Tool("HTPD", "pdfium", command=HTPD, call="htpd convert file.pdf --md"),
    Tool("PyMuPDF4LLM without OCR", "mupdf", "pymupdf", mupdf("pymupdf.open(path).to_markdown(use_ocr=False)"),
         no_ocr_of="PyMuPDF4LLM"),
    Tool("Docling without OCR", "docling-parse", "docling[rapidocr]", DOCLING.replace("{options}", NO_OCR),
         no_ocr_of="Docling"),
    Tool("HTPD without OCR", "pdfium", command=(*HTPD, "--ocr", "off"), no_ocr_of="HTPD"),
]
WITNESSES = ("pdftotext", "pypdf", "PyMuPDF")     # their plain text stands for what a PDF holds (text_score.noise)

# Runs in the environment of a tool: warm.pdf is converted first and not counted (a library loads its models once).
WORKER = """
import json, signal, sys, time
{code}
log, warm, jobs = json.load(sys.stdin)
if warm:
    convert(warm)
for name, pdf, out in jobs:
    signal.alarm({limit})
    start, error = time.perf_counter(), ""
    try:
        text = convert(pdf)
        with open(out, "w", encoding="utf-8", errors="replace", newline="") as file:
            file.write(text)
    except Exception as e:
        error = type(e).__name__
    seconds = time.perf_counter() - start
    with open(log, "a") as file:
        file.write(json.dumps(dict(article=name, seconds=seconds, error=error)) + chr(10))
"""
TOKENIZER = "openai/gpt-oss-20b"
COUNTER = """
import json, sys
from tokenizers import Tokenizer
encode = Tokenizer.from_pretrained(sys.argv[1]).compile().encode
print(sum(len(encode(open(path, encoding="utf-8", newline="").read()).ids) for path in json.load(sys.stdin)))
"""


class Bench:
    """Where the tools and their outputs are."""

    def __init__(self, venvs: Path, out: Path, htpd: Path) -> None:
        self.venvs, self.out, self.htpd = venvs.resolve(), out.resolve(), htpd.resolve()

    def python(self, folder: str) -> Path:
        return self.venvs / folder / "bin" / "python"

    def command(self, tool: Tool, pdf="", out="") -> list[str]:
        return [part.format(htpd=self.htpd, pdf=pdf, out=out) for part in tool.command]

    def installed(self, tool: Tool) -> bool:
        return self.python(tool.folder).exists() if tool.package else shutil.which(self.command(tool)[0]) is not None

    def version(self, tool: Tool) -> str:
        if tool.package:
            code = f"from importlib.metadata import version; print(version({tool.folder!r}))"
            command = [self.python(tool.folder), "-I", "-c", code]
        else:
            command = [self.command(tool)[0], "--version" if tool.engine == "pdfium" else "-v"]
        done = subprocess.run(command, capture_output=True, text=True)
        number = next(word for word in (done.stdout + done.stderr).split() if word[0].isdigit())
        if tool.engine != "pdfium":
            return number
        commit = subprocess.run(["git", "-C", ROOT, "rev-parse", "--short", "HEAD"], capture_output=True, text=True).stdout
        return f"{number} (commit {commit.strip()})" if commit else number

    def convert(self, tool: Tool, jobs: list[tuple[str, Path, Path]], log: Path, warm: Path | None = None) -> None:
        """Runs a tool over (name, PDF, output), one after the other, and writes a line into the log after each.
        What has a line there is not converted again."""
        def note(name: str, seconds: float, error: str) -> None:
            with log.open("a") as file:
                file.write(json.dumps({"article": name, "seconds": seconds, "error": error}) + "\n")

        def left() -> list[tuple[str, Path, Path]]:
            done = {line["article"] for line in read_log(log)}
            return [job for job in jobs if job[0] not in done]

        for _name, _pdf, out in left():
            out.unlink(missing_ok=True)
        if tool.command:
            for name, pdf, out in left():
                start = time.perf_counter()
                try:
                    code = subprocess.run(self.command(tool, pdf, out), stdout=subprocess.DEVNULL,
                                          stderr=subprocess.DEVNULL, timeout=LIMIT).returncode
                except subprocess.TimeoutExpired:
                    code = "timeout"
                note(name, time.perf_counter() - start, f"exit code {code}" if code else "")
            return
        code = WORKER.replace("{code}", tool.code).replace("{limit}", str(LIMIT))
        while work := left():
            subprocess.run([self.python(tool.folder), "-I", "-c", code], text=True, cwd=log.parent,
                           input=json.dumps([str(log), str(warm or ""), [list(map(str, job)) for job in work]]),
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if rest := left():             # the process died on the next PDF: this one failed, the others go on
                note(rest[0][0], 0.0, "the program died")

    def first_page(self, tool: Tool, pdf: Path, times: int = 3) -> float | None:
        """Seconds from the start of the program until a PDF of one page is done: the fastest of three.
        None when the tool does not work here."""
        seconds, log, out = [], pdf.with_suffix(".jsonl"), pdf.with_suffix(".md")
        for _ in range(times):
            log.unlink(missing_ok=True)
            start = time.perf_counter()
            self.convert(tool, [("first", pdf, out)], log)
            seconds.append(time.perf_counter() - start)
        return None if read_log(log)[0]["error"] else min(seconds)

    def tokens(self, paths: list[Path]) -> int | None:
        """What the outputs cost an AI model, or None when no tokenizer is installed."""
        python = self.python("tokenizers")
        if not python.exists():
            return None
        done = subprocess.run([python, "-I", "-c", COUNTER, TOKENIZER], input=json.dumps(list(map(str, paths))),
                              capture_output=True, text=True, cwd="/")
        if done.returncode:
            sys.exit(f"The tokenizer failed: {done.stderr.strip().splitlines()[-1]}")
        return int(done.stdout)

    def install(self, known: dict) -> None:
        """A virtual environment for each library, with the versions of compare-tools.json."""
        versions = {tool.folder: known.get(tool.name, {}).get("version") for tool in TOOLS if tool.package}
        packages = {tool.folder: [tool.package + (f"=={versions[tool.folder]}" if versions[tool.folder] else "")]
                    for tool in TOOLS if tool.package}
        for folder, names in {**packages, "tokenizers": ["tokenizers", "huggingface_hub"]}.items():
            print("installing", *names, flush=True)
            subprocess.run([sys.executable, "-m", "venv", self.venvs / folder], check=True)
            subprocess.run([self.python(folder), "-m", "pip", "install", "--quiet", *names], check=True)


def read_log(log: Path) -> list[dict]:
    return [json.loads(line) for line in log.read_text().splitlines()] if log.exists() else []


# ---------------------------------------------------------------------------------------------
# Convert and score


def pages_of(pdf: Path) -> int:
    done = subprocess.run(["pdfinfo", pdf], capture_output=True, text=True, errors="replace")
    return next(int(line.split()[1]) for line in done.stdout.splitlines() if line.startswith("Pages:"))


def score_article(job: tuple[Path, dict[str, tuple[str, Path]]]) -> dict[str, dict[str, int]]:
    """The numbers of all tools for one article. job: the XML, and the engine and the output of each tool."""
    xml, files = job
    truth = text_score.truth(xml.read_bytes())
    texts = {name: path.read_text(encoding="utf-8", errors="replace") if path.exists() else ""
             for name, (_engine, path) in files.items()}
    outputs = {name: text_score.read(text) for name, text in texts.items()}
    numbers = {}
    for name, out in outputs.items():
        others = [Counter(outputs[w].words) for w in WITNESSES if w in files and files[w][0] != files[name][0]]
        numbers[name] = text_score.score(truth, out) | {
            "out_words": len(out.words), "noise": text_score.noise(out, [truth["all"], *others]),
            "words_and_signs": count_tokens(texts[name]),
            "numbered_pages": len(set(text_score.MARK.findall(texts[name]))), "page_breaks": texts[name].count("\f")}
    return numbers


def run(args, bench: Bench) -> None:
    pdfs = [pdf for pdf in sorted((articles.FOLDER / SETS[args.set]).glob("*.pdf")) if re.search(args.only, pdf.name)]
    if not pdfs:
        sys.exit("No articles: python3 tests/bench/run_bench.py --fetch --set articles,articles-test")
    pages = sum(map(pages_of, pdfs))
    print(f"{args.set}: {len(pdfs)} articles, {pages} pages", flush=True)
    first = bench.out / "first-page.pdf"     # one page, for the time to start: page 1 of an article of the first set
    if not first.exists():
        bench.out.mkdir(parents=True, exist_ok=True)
        subprocess.run(["pdfseparate", "-f", "1", "-l", "1", min((articles.FOLDER / "dev").glob("*.pdf")), first],
                       check=True, stderr=subprocess.DEVNULL)

    tools, missing, results = [], [], {}
    for tool in TOOLS:
        if args.tools and tool.name not in args.tools:
            continue
        first_page = bench.first_page(tool, first, 3 if args.times else 1) if bench.installed(tool) else None
        if first_page is None:
            missing.append(tool.name)
            print(f"{tool.name}: not installed or not working, left out")
            continue
        folder = bench.out / args.set / tool.name
        folder.mkdir(parents=True, exist_ok=True)
        log = folder / ("done.jsonl" if args.times else "done-without-times.jsonl")
        if args.again:
            log.unlink(missing_ok=True)
        start, before = time.perf_counter(), len(read_log(log))
        bench.convert(tool, [(pdf.stem, pdf, folder / f"{pdf.stem}.md") for pdf in pdfs], log, warm=first)
        lines = [line for line in read_log(log) if line["article"] in {pdf.stem for pdf in pdfs}]
        failed = {line["article"]: line["error"] for line in lines if line["error"]}
        entry = results[tool.name] = {"version": bench.version(tool), "failed": len(failed)}
        if args.times:
            entry["seconds"] = round(sum(line["seconds"] for line in lines), 2)
            entry["first_page"] = round(first_page, 2)
        tools.append(tool)
        print(f"{tool.name} {entry['version']}: {len(read_log(log)) - before} converted in "
              f"{time.perf_counter() - start:.0f} s",
              f"FAILED: {failed}" if failed else "", flush=True)

    files = {pdf: {t.name: (t.engine, bench.out / args.set / t.name / f"{pdf.stem}.md") for t in tools} for pdf in pdfs}
    with ProcessPoolExecutor(args.jobs) as pool:
        scored = list(pool.map(score_article, [(pdf.with_suffix(".xml"), files[pdf]) for pdf in pdfs]))
    for tool in tools:
        total = Counter()
        for numbers in scored:
            total.update(numbers[tool.name])
        if not all(name in results for name in WITNESSES):
            del total["noise"]
        tokens = bench.tokens([path for f in files.values() if (path := f[tool.name][1]).exists()])
        results[tool.name] |= dict(total) | ({"tokens": tokens} if tokens else {})
    data = read_numbers(args.numbers)
    data[args.set] = {"date": time.strftime("%Y-%m-%d", time.gmtime()), "machine": machine(), "articles": len(pdfs),
                      "pages": pages, "not_installed": missing, "tools": results}
    args.numbers.write_text(json.dumps(data, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
    if args.details and args.set == "articles":
        rows = {pdf.stem: numbers for pdf, numbers in zip(pdfs, scored)}
        args.details.write_text(json.dumps(rows, indent=1), encoding="utf-8")


def read_numbers(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}


def machine() -> str:
    info = Path("/proc/cpuinfo")
    names = re.findall(r"^model name\s*: (.*)$", info.read_text(), re.M) if info.exists() else []
    return f"{os.cpu_count()} processors ({names[0] if names else platform.machine()}), no graphics card used"


# ---------------------------------------------------------------------------------------------
# The page


def share(part: str, of: str):
    return lambda t, d: t[part] / t[of] if t.get(of) and part in t else None


def written(part: str, of: str, value):
    """Nothing for a tool that does not write such parts: it has less than one in a hundred of them by chance."""
    return lambda t, d: value(t, d) if t[part] >= 0.01 * t[of] else None


def without_ocr(t, d):
    other = next((d["tools"].get(tool.name) for tool in TOOLS if tool.no_ocr_of and d["tools"].get(tool.no_ocr_of) is t), t)
    return share("noise", "out_words")(other, d) if other else None


def says_the_page(t, d) -> str:
    if t["numbered_pages"] >= 0.9 * d["pages"]:
        return "yes"
    return "only where a page ends" if t["page_breaks"] >= 0.9 * (d["pages"] - d["articles"]) else "no"


# title, value of (tool, set), how it is written, what is best
ROWS = [
    ("Words of the article found, in the right order", share("words_ok", "words"), "{:.1%}", max),
    ("Paragraphs in one piece", share("paras_ok", "paras"), "{:.1%}", max),
    ("Paragraphs set apart from the text around them",
     written("paras_alone", "paras", share("paras_alone", "paras")), "{:.1%}", max),
    ("Headings found", written("heads_ok", "heads", share("heads_ok", "heads")), "{:.1%}", max),
    ("Headings written that are no title of the article",
     written("heads_ok", "heads", share("heads_false", "out_heads")), "{:.1%}", min),
    ("Table cells in the right row", written("cells_ok", "cells", share("cells_ok", "cells")), "{:.1%}", max),
    ("Tables with 90 % of their cells right", written("cells_ok", "cells", share("tables_ok", "tables")), "{:.1%}", max),
    ("Special signs found (± ≤ × μ β ...)", share("signs_ok", "signs"), "{:.1%}", max),
    ("Words that the PDF does not hold, or written twice", share("noise", "out_words"), "{:.1%}", min),
    ("The same with OCR switched off", without_ocr, "{:.1%}", min),
    ("Says on which page a text stands", says_the_page, "{}", None),
    ("Tokens per page", lambda t, d: t["tokens"] / d["pages"] if "tokens" in t else None, "{:,.0f}", min),
    ("Seconds per page", lambda t, d: t["seconds"] / d["pages"] if "seconds" in t else None, "{:.3f}", min),
    ("Seconds until the first page is done", lambda t, d: t.get("first_page"), "{:.2f}", min),
]


def show(form: str, value) -> str:
    return "-" if value is None else form.format(value).replace("%", " %")


def table(d: dict, rows=ROWS) -> list[str]:
    names = sorted((tool.name for tool in TOOLS if tool.name in d["tools"] and not tool.no_ocr_of), key=lambda name: name != "HTPD")
    lines = ["| | " + " | ".join(names) + " |", "|---|" + "---:|" * len(names)]
    for title, value, form, best in rows:
        values = [value(d["tools"][name], d) for name in names]
        if all(v is None for v in values):
            continue
        top = show(form, best(v for v in values if v is not None)) if best else None
        cells = [show(form, v) for v in values]
        lines.append(f"| {title} | " + " | ".join(f"**{cell}**" if cell == top else cell for cell in cells) + " |")
    return lines


def compared(d: dict) -> list[str]:
    """Where HTPD is better and where another tool is, from the numbers."""
    better, worse, same = [], [], []
    for title, value, form, best in ROWS:
        if best is None:
            continue
        values = {tool.name: value(d["tools"][tool.name], d) for tool in TOOLS
                  if tool.name in d["tools"] and not tool.no_ocr_of}
        others = sorted(((v, name) for name, v in values.items() if v is not None and name != "HTPD"), reverse=best is max)
        if values["HTPD"] is None or not others:
            continue
        own = show(form, values["HTPD"])
        ahead = [f"{name} {show(form, v)}" for v, name in others if best(v, values["HTPD"]) == v and show(form, v) != own]
        equal = [name for v, name in others if show(form, v) == own]
        if ahead:
            worse.append(f"* {title}: {', '.join(ahead)}; HTPD {own}")
        elif equal:
            same.append(f"* {title}: {own}, as {', '.join(equal)}")
        else:
            better.append(f"* {title}: {own}; next is {others[0][1]} with {show(form, others[0][0])}")
    parts = []
    for head, lines in (("HTPD is better than every other tool in:", better), ("Another tool is better in:", worse),
                        ("HTPD is best together with another tool in:", same)):
        parts += [head, "", *lines, ""] if lines else []
    return parts


def results(data: dict) -> str:
    """The part of docs/BENCHMARK.md that is made from the numbers."""
    test, first = data.get("articles-test"), data.get("articles")
    if not test:
        return "The numbers follow: `python3 tests/bench/compare_tools.py --times` writes them here.\n"
    lines = [f"{test['articles']} scientific articles, {test['pages']} pages, measured on {test['date']}. "
             "The best number of each row is bold; `-`: the tool does not write this.", "", *table(test), ""]
    failed = [f"{name} on {t['failed']}" for name, t in test["tools"].items() if t["failed"]]
    if failed:
        lines += ["No output (counted as empty): " + ", ".join(failed) + " articles.", ""]
    if test["not_installed"]:
        lines += ["Not installed on this machine: " + ", ".join(test["not_installed"]) + ".", ""]
    if "HTPD" in test["tools"]:
        lines += ["## Where HTPD is better, and where another tool is", "", *compared(test)]
    lines += ["## The tools", "", f"All ran on {test['machine']}.", "", "| Tool | Version | Called with |", "|---|---|---|"]
    lines += [f"| {tool.name} | {test['tools'][tool.name]['version']} | `{tool.call}` |"
              for tool in TOOLS if tool.name in test["tools"] and not tool.no_ocr_of]
    if first:
        lines += ["", "## The articles that HTPD was developed with", "",
                  f"The same for the other set: {first['articles']} articles, {first['pages']} pages. HTPD was made better by "
                  "looking into them, so only the first table is a fair measure of HTPD. When both tables say about the "
                  "same, HTPD has not learned the articles by heart.", "", *table(first)]
    return "\n".join(lines) + "\n"


SHORT = ("Words of the article found, in the right order", "Paragraphs in one piece", "Headings found", "Table cells in the right row",
         "Special signs found (± ≤ × μ β ...)", "Tokens per page", "Seconds per page")


def short(data: dict) -> str:
    """The part of README.md that is made from the numbers."""
    test = data["articles-test"]
    return "\n".join([f"{test['articles']} scientific articles, {test['pages']} pages, each with its true text from the publisher. "
                      "The best number of a row is bold; `-`: the tool does not write this.", "",
                      *table(test, [row for row in ROWS if row[0] in SHORT])]) + "\n"


BEGIN, END = "<!-- made by tests/bench/compare_tools.py: begin -->\n", "<!-- made by tests/bench/compare_tools.py: end -->\n"


def write_page(data: dict, page: Path, part) -> None:
    before, rest = page.read_text(encoding="utf-8").split(BEGIN)
    page.write_text(before + BEGIN + "\n" + part(data) + "\n" + END + rest.split(END)[1], encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--set", choices=SETS, default="articles-test")
    parser.add_argument("--times", action="store_true", help="keep the times: the machine must do nothing else")
    parser.add_argument("--tools", type=lambda names: names.split(","), help="only these, by their name in the table")
    parser.add_argument("--only", default="", help="only the articles whose name matches this expression")
    parser.add_argument("--again", action="store_true", help="convert again what is there")
    parser.add_argument("--jobs", type=int, default=os.cpu_count(), help="articles scored at the same time")
    parser.add_argument("--install", action="store_true", help="only make the virtual environments of the tools")
    parser.add_argument("--report", action="store_true", help="only write the page again")
    parser.add_argument("--converter", type=Path, default=ROOT / "build" / "htpd")
    parser.add_argument("--venvs", type=Path, default=ROOT / "build" / "tools")
    parser.add_argument("--out", type=Path, default=ROOT / "build" / "compare")
    parser.add_argument("--numbers", type=Path, default=NUMBERS, help="another file: the page is then not written")
    parser.add_argument("--details", type=Path, help="a file for the numbers of each article (not for articles-test)")
    args = parser.parse_args()
    bench = Bench(args.venvs, args.out, args.converter)
    if args.install:
        return bench.install(read_numbers(args.numbers).get("articles-test", {}).get("tools", {}))
    if not args.report:
        if (args.tools or args.only) and args.numbers == NUMBERS:
            sys.exit(f"A trial with some of the tools or articles does not go into {NUMBERS.name}: give --numbers FILE.")
        run(args, bench)
    if args.numbers == NUMBERS:
        write_page(read_numbers(NUMBERS), PAGE, results)
        write_page(read_numbers(NUMBERS), README, short)


if __name__ == "__main__":
    main()
