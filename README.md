<p align="center">
  <img src="docs/assets/banner.svg" alt="HTPD - Hyper Text Portable Document" width="100%">
</p>

<p align="center">
  <a href="https://github.com/narendrachampaneri/htpd/releases/latest"><img src="https://img.shields.io/github/v/release/narendrachampaneri/htpd?label=release" alt="Release"></a>
  <a href="https://github.com/narendrachampaneri/htpd/actions/workflows/tests.yml"><img src="https://img.shields.io/github/actions/workflow/status/narendrachampaneri/htpd/tests.yml?branch=main&label=tests" alt="Tests"></a>
  <a href="https://pypi.org/project/htpd-reader/"><img src="https://img.shields.io/pypi/v/htpd-reader?label=pypi" alt="PyPI"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache--2.0-blue" alt="License: Apache-2.0"></a>
</p>

**Ask a PDF. Get the lines that answer, word for word, with their pages. Give them to any AI.**

An AI that gets a whole manual reads a hundred thousand tokens to find one number, and it reads them again in
every chat. HTPD finds the place first. A small neural network inside the program reads your question and the
document, and hands over only the passages that answer.

It is one program for your own computer. No account, no cloud, no Python, no graphics card.

<p align="center">
  <img src="docs/assets/demo.svg" alt="Two questions about a manual, answered by htpd ask with the exact lines and their pages" width="100%">
</p>

<!-- made by tests/bench/claude_test.py: begin -->

| What Claude gets for one question about a manual of 119 pages | Tokens | Right answers |
|---|---:|---:|
| Whole PDF as plain text | 100,296 | 20 of 20 |
| Whole PDF, `htpd convert --md` | 84,774 | 20 of 20 |
| **`htpd ask`** | 1,691 | 20 of 20 |

`htpd ask` needs 1.5 s for the first question about this PDF and 0.2 s for each question after it, on 4 processors (Intel(R) Xeon(R) Processor @ 2.30GHz), no graphics card used.

<!-- made by tests/bench/claude_test.py: end -->

## Install

Linux, and Windows with [WSL](https://learn.microsoft.com/windows/wsl/install):

```sh
curl -L https://github.com/narendrachampaneri/htpd/releases/latest/download/htpd-linux-x64.tar.gz | tar xz
./htpd-linux-x64/htpd ask manual.pdf "How hot may it get?"
```

On Arm take `htpd-linux-arm64.tar.gz`. To read scanned pages too: `sudo apt install tesseract-ocr`.
Building it yourself takes three commands: [`docs/CONVERTER.md`](docs/CONVERTER.md#build).

## Use

**Ask a PDF.** Copy the output into any chat, below your question.

```sh
htpd ask manual.pdf "How hot may it get?" "Which fuse does it need?"
```

**Let your AI ask by itself.** `htpd mcp` is a server for every program that speaks the Model Context Protocol:
Claude, Cursor, VS Code, Gemini CLI, Codex and more ([settings for each](docs/AI-APPS.md)).

```sh
claude mcp add htpd -- /path/to/htpd mcp        # Claude Code
```

**Give a chat the whole document** as one small file, in place of the PDF:

```sh
htpd convert manual.pdf --md                    # writes manual.md
```

**Keep everything**, also the pictures of the figures, in one file that tools can read
([the format](docs/FORMAT.md)):

```sh
htpd convert manual.pdf --single                # writes manual.htpd
```

## How good is it

**Finding the answer.** 538 questions about 40 documents that the network never saw: manuals, reports, articles. How
often do the words that answer stand in the text that the AI gets?

<!-- numbers, short: hidden test, answer in the text -->
| What the AI gets, at most | 500 tokens | 1,000 tokens | 2,000 tokens | 3,000 tokens |
|---|---:|---:|---:|---:|
| **`htpd ask`** | **77.3 %** | **82.3 %** | **87.2 %** | **88.5 %** |
| Pieces of 100 words, found by a neural network (bge-small-en-v1.5) | 61.5 % | 71.4 % | 80.1 % | 84.4 % |
| Pieces of 100 words, found by their words (BM25) | 61.9 % | 68.8 % | 78.1 % | 81.6 % |
<!-- numbers: end -->

With half the text HTPD still hands over the answer more often than a usual search. A token is one word or sign here, as
the option `--tokens` counts them; Claude makes about 1.7 of its own tokens of each. All numbers, and how the questions
were made: [model card](model/search/README.md#how-good-it-is).

**Reading the PDF.** HTPD beside other free tools that make text of a PDF:

<!-- made by tests/bench/compare_tools.py: begin -->

65 scientific articles, 797 pages, each with its true text from the publisher. The best number of a row is bold; `-`: the tool does not write this.

| | HTPD | pdftotext | pypdf | PyMuPDF | PyMuPDF4LLM | MarkItDown | Docling |
|---|---:|---:|---:|---:|---:|---:|---:|
| Words of the article found, in the right order | **99.6 %** | 94.7 % | 97.7 % | 98.8 % | 98.1 % | 54.8 % | **99.6 %** |
| Paragraphs in one piece | **95.9 %** | 80.8 % | 82.6 % | 86.0 % | 83.8 % | 25.3 % | 93.9 % |
| Headings found | **86.7 %** | - | - | - | 81.6 % | - | 83.8 % |
| Table cells in the right row | **93.0 %** | - | - | - | 86.4 % | 38.4 % | 88.6 % |
| Special signs found (± ≤ × μ β ...) | **98.0 %** | 83.0 % | 83.5 % | 83.2 % | 83.4 % | 83.1 % | 79.9 % |
| Tokens per page | **1,097** | 1,132 | 1,147 | 1,143 | 1,298 | 1,301 | 1,113 |
| Seconds per page | 0.042 | 0.007 | 0.018 | **0.002** | 0.348 | 0.092 | 1.847 |

<!-- made by tests/bench/compare_tools.py: end -->

Programs in this repository made all tables on this page. How they count, what they do not show, and where another tool is
better: [`docs/BENCHMARK.md`](docs/BENCHMARK.md).

## How it works

```mermaid
flowchart LR
    PDF[PDF] --> C["Convert<br>text, pages, headings, tables"]
    C --> P["Passages<br>about 70 words each"]
    Q[Question] --> F
    P --> F["Find<br>by words and by meaning"]
    F --> J["Read<br>a neural network scores<br>the best 100"]
    J --> A["The best passages<br>with their pages"]
    A --> AI[Any AI]
```

1. **Convert.** The program reads every character with its place on the page. It removes repeated headers, finds the
   headings, keeps tables as rows, and puts columns into the right order. Scanned pages go through OCR.
2. **Find.** A word search and a table of word vectors pick the best 100 passages, also when question and document
   use different words ("hot" and "temperature").
3. **Read.** A neural network with six layers reads the question together with each passage. It was trained for this work
   on 7,950 questions ([model card](model/search/README.md)). It is a part of the program and runs on a normal
   processor.
4. **Hand over.** The best passages come out word for word. HTPD never writes a sentence of its own.

## Limits

- It finds passages, it does not answer. They are the closest ones of the document: an AI or a person reads them and
  sees whether the answer is there.
- The network was trained on English. In other languages the word search does most of the work.
- What only a picture shows cannot be found, except for words that OCR reads.
- The ready program is for Linux. Windows and macOS are [planned](docs/ROADMAP.md).

## Documents

| | |
|---|---|
| [Ask a PDF](docs/ASK.md) | `htpd ask` and `htpd mcp`: all options, how it works |
| [Convert a PDF](docs/CONVERTER.md) | `htpd convert`: build, options, limits |
| [Your AI program](docs/AI-APPS.md) | Claude, ChatGPT, Gemini, Cursor, VS Code, Codex |
| [The format](docs/FORMAT.md) | What stands in an HTPD file, exact enough to write your own reader |
| [Benchmark](docs/BENCHMARK.md) | How HTPD and other free tools were measured |
| [Everything else](docs/README.md) | Inside the converter, the networks, the roadmap |

There is also a reader in pure Python, without dependencies: [`pip install htpd-reader`](reader/README.md). And
[HTPD Studio](https://htpd-studio.ai.studio/) in the browser.

## Help

Questions, wrong output, ideas: [open an issue](https://github.com/narendrachampaneri/htpd/issues). A PDF that comes
out wrong is the most useful thing you can send. For changes read [`CONTRIBUTING.md`](CONTRIBUTING.md).

## License

[Apache License 2.0](LICENSE), also for commercial use. PDFium and the networks that the training started from have
their own free licenses: [`NOTICE`](NOTICE).

<!-- mcp-name: io.github.narendrachampaneri/htpd -->
