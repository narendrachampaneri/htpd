# HTPD beside other tools

Three tests:

1. **Reading a PDF**: this page, from here on. HTPD and six other free tools
   make text of the same articles.
2. **[What one question costs an AI](#what-one-question-costs-an-ai)**: Claude
   answers the same questions with the whole PDF and with `htpd ask`.
3. **Finding the answer**: how often the passages of `htpd ask` hold it, beside
   the usual ways to search. That stands in the
   [model card](../model/search/README.md#how-good-it-is) of the network.

How good is the text that a free tool makes of a PDF, when an AI model shall
read it? Same articles, same rules, same machine, every tool with its default
settings. Where another tool is better, the page says so.

All numbers between here and "How it was measured" are written by
`tests/bench/compare_tools.py`. None is typed by hand.

<!-- made by tests/bench/compare_tools.py: begin -->

65 scientific articles, 797 pages, measured on 2026-12-25. The best number of each row is bold; `-`: the tool does not write this.

| | HTPD | pdftotext | pypdf | PyMuPDF | PyMuPDF4LLM | MarkItDown | Docling |
|---|---:|---:|---:|---:|---:|---:|---:|
| Words of the article found, in the right order | **99.6 %** | 94.7 % | 97.7 % | 98.8 % | 98.1 % | 54.8 % | **99.6 %** |
| Paragraphs in one piece | **95.9 %** | 80.8 % | 82.6 % | 86.0 % | 83.8 % | 25.3 % | 93.9 % |
| Paragraphs set apart from the text around them | 83.7 % | 13.0 % | 1.2 % | 1.2 % | 77.2 % | 15.4 % | **88.1 %** |
| Headings found | **87.1 %** | - | - | - | 81.6 % | - | 83.8 % |
| Headings written that are no title of the article | **8.2 %** | - | - | - | 15.2 % | - | 18.5 % |
| Table cells in the right row | **93.0 %** | - | - | - | 86.4 % | 38.4 % | 88.6 % |
| Tables with 90 % of their cells right | **80.5 %** | - | - | - | 67.9 % | 9.4 % | 67.3 % |
| Special signs found (± ≤ × μ β ...) | **98.0 %** | 83.0 % | 83.5 % | 83.2 % | 83.4 % | 83.1 % | 79.9 % |
| Words that the PDF does not hold, or written twice | 1.8 % | 0.4 % | 0.7 % | **0.1 %** | 2.1 % | 9.8 % | 0.7 % |
| The same with OCR switched off | 0.6 % | 0.4 % | 0.7 % | **0.1 %** | 0.5 % | 9.8 % | 0.5 % |
| Says on which page a text stands | yes | only where a page ends | only where a page ends | only where a page ends | no | no | no |
| Tokens per page | **1,097** | 1,132 | 1,147 | 1,143 | 1,298 | 1,301 | 1,113 |
| Seconds per page | 0.040 | 0.007 | 0.018 | **0.002** | 0.348 | 0.092 | 1.847 |
| Seconds until the first page is done | 0.06 | **0.02** | 0.10 | 0.12 | 0.71 | 0.45 | 7.70 |

## Where HTPD is better, and where another tool is

HTPD is better than every other tool in:

* Paragraphs in one piece: 95.9 %; next is Docling with 93.9 %
* Headings found: 87.1 %; next is Docling with 83.8 %
* Headings written that are no title of the article: 8.2 %; next is PyMuPDF4LLM with 15.2 %
* Table cells in the right row: 93.0 %; next is Docling with 88.6 %
* Tables with 90 % of their cells right: 80.5 %; next is PyMuPDF4LLM with 67.9 %
* Special signs found (± ≤ × μ β ...): 98.0 %; next is pypdf with 83.5 %
* Tokens per page: 1,097; next is Docling with 1,113

Another tool is better in:

* Paragraphs set apart from the text around them: Docling 88.1 %; HTPD 83.7 %
* Words that the PDF does not hold, or written twice: PyMuPDF 0.1 %, pdftotext 0.4 %, Docling 0.7 %, pypdf 0.7 %; HTPD 1.8 %
* The same with OCR switched off: PyMuPDF 0.1 %, pdftotext 0.4 %, Docling 0.5 %, PyMuPDF4LLM 0.5 %; HTPD 0.6 %
* Seconds per page: PyMuPDF 0.002, pdftotext 0.007, pypdf 0.018; HTPD 0.040
* Seconds until the first page is done: pdftotext 0.02; HTPD 0.06

HTPD is best together with another tool in:

* Words of the article found, in the right order: 99.6 %, as Docling

## The tools

All ran on 4 processors (Intel(R) Xeon(R) Processor @ 2.30GHz), no graphics card used.

| Tool | Version | Called with |
|---|---|---|
| pdftotext | 24.02.0 | `pdftotext file.pdf` |
| pypdf | 7.4.2 | `page.extract_text() of every page` |
| PyMuPDF | 2.3 | `page.get_text() of every page` |
| PyMuPDF4LLM | 2.3 | `pymupdf.open("file.pdf").to_markdown()` |
| MarkItDown | 0.1.10 | `MarkItDown().convert("file.pdf").markdown` |
| Docling | 2.159.2 | `DocumentConverter().convert("file.pdf").document.export_to_markdown()` |
| HTPD | 0.1.2 (commit e0e8344) | `htpd convert file.pdf --md` |

<!-- made by tests/bench/compare_tools.py: end -->

This HTPD became release 0.2.0: the release writes the same files for the 65 articles, byte for byte.

## How it was measured

**The truth.** PubMed Central has every article twice: as the PDF of the
publisher, and as XML in which each heading, paragraph and table cell of the
same text is marked. The XML is the truth. The articles are a random sample
with a free licence ([`articles.list`](../tests/bench/articles.list)); nobody
picked them by hand. Nobody looked into the 65 articles of the first table:
they are only counted.

**One scorer for all.** [`text_score.py`](../tests/bench/text_score.py) reads
Markdown and plain text, and does not know which tool wrote it. It first takes
the marks of every format away: page marks, picture links, comments, tags,
bold and italic. Then it counts:

| Row | What is counted |
|---|---|
| Words of the article found, in the right order | The words of the abstract and the text. A word that is broken at the end of a line and left so (`in-` / `duced`), or that is stuck to the next word, is not found. Headers, tables and captions between the words do no harm |
| Paragraphs in one piece | Paragraphs of twelve words or more. At least 85 % of the paragraph must stand together, with at most three words of other text in between. A page header, a footnote or another column in the middle breaks it; an empty line does not |
| Paragraphs set apart from the text around them | The paragraph is a block of its own, with an empty line before and after it. So a program (or an AI model) can see where it begins and ends |
| Headings found | Titles of the text that are a heading (`#`) of the output. Numbers, blanks and hyphens do not matter. The level is not judged |
| Headings written that are no title of the article | Some of them are real headings of the page that the XML does not mark ("Author details"). This is the same for every tool |
| Table cells in the right row | Cells with text. A cell must have the same letters, digits and signs, and must stand in the row with its neighbours. Blanks and hyphens between letters do not matter. The column is not judged |
| Special signs found | Greek letters and signs of mathematics and units. Many PDFs store them under a wrong code |
| Words that the PDF does not hold, or written twice | Words that stand neither in the XML nor in the plain text that pdftotext, pypdf and PyMuPDF read from the same PDF, or that stand there less often. For these three tools, only the other two count |
| The same with OCR switched off | PyMuPDF4LLM, Docling and HTPD also read text in pictures. No text layer holds such words, so nobody can say how many of them are right. This row shows the tools without it |
| Tokens per page | What an AI model has to read, counted with the tokenizer of OpenAI's gpt-oss |
| Says on which page a text stands | Page marks in the output |
| Seconds per page | One process, one PDF after the other, nothing else running. The start is not counted for a library; `pdftotext` and `htpd` start again for every PDF |
| Seconds until the first page is done | From the start of the program: loading libraries and models, and one page |

A `-` stands where a tool does not write such a thing at all: plain text has no
headings and no tables.

**Fair play.** The scorer was checked by eye on articles of the other set (100
articles, there to look into) for every tool, above all where a tool looked bad:
is it the tool, or is it the scorer? Its rules have tests of their own, with the
same text written in the ways of the different tools.

## What this comparison does not say

* It is about **scientific articles** only, almost all in English, with a text
  layer. Scans, manuals, invoices or slides can give another order.
* **HTPD had an advantage.** Its rules were made with the other 100 articles of
  the same source, and its numbers on the 65 were watched on the way. The other
  tools were made without this list.
* **Default settings.** Most tools have switches that make one row better and
  another worse. PyMuPDF4LLM can leave out headers and footers and can write
  page breaks; Docling can write page breaks, too, and knows the page of every
  part in its own data format; HTPD is faster without pictures and OCR.
* `pypdf` and `PyMuPDF` give the text page by page. A program that calls them
  knows the page, even when the text does not say it.
* MarkItDown reads many pages with two columns line by line, across both columns. Its words are all
  there, but not in the order in which a person reads them: that is why its first two rows are low.
* Formulas are not judged, nor are captions, references, pictures, the columns
  of a table and the level of a heading.
* The times are those of **one machine** without a graphics card. Docling is
  much faster with one.
* Docling writes the text of a wide table cell into every column that the cell
  covers. Such words count as written twice, although they can help a reader.

## What one question costs an AI

One manual, the [RISC-V Debug Specification](https://github.com/riscv/riscv-debug-spec) (free licence), and 20 questions
about it ([`claude-questions.jsonl`](../tests/bench/claude-questions.jsonl)): facts, values from tables, answers that stand in
two places, and three questions that the manual does not answer. Claude got the text and the questions in one chat, without
tools, and the order to use nothing else.

<!-- made by tests/bench/claude_test.py: begin -->

| What Claude gets for one question about a manual of 119 pages | Tokens | Right answers |
|---|---:|---:|
| Whole PDF as plain text | 100,296 | 20 of 20 |
| Whole PDF, `htpd convert --md` | 84,774 | 20 of 20 |
| **`htpd ask`** | 1,691 | 20 of 20 |

`htpd ask` needs 1.5 s for the first question about this PDF and 0.2 s for each question after it, on 4 processors (Intel(R) Xeon(R) Processor @ 2.30GHz), no graphics card used.

<!-- made by tests/bench/claude_test.py: end -->

* The tokens are those that Claude counts. With the whole text they are the same for one question and for twenty, but
  every new chat reads them again. For `htpd ask` they are divided by the 20 questions.
* All answers stand beside the right ones in [`claude-test.json`](../tests/bench/claude-test.json), so everybody can check
  the verdict. An AI compared them, not a person.
* It is one manual, and its questions use many words of the document. The harder test is the one of the
  [model card](../model/search/README.md#how-good-it-is): 538 questions about 40 documents, 233 of them in the everyday
  words of people who do not know the document.

## Do it again

You need Python 3.11 or newer, `pdftotext` (poppler-utils), Tesseract, and about 10 GB
of disk for the other tools.

```sh
make                                                                      # builds build/htpd
python3 tests/bench/run_bench.py --fetch --set articles,articles-test     # the articles, 220 MB
python3 tests/bench/compare_tools.py --install                            # the other tools, into build/tools
python3 tests/bench/compare_tools.py --times                              # the first table
python3 tests/bench/compare_tools.py --times --set articles               # the table of the other 100 articles
```

The test with Claude needs [Claude Code](https://claude.com/claude-code), and it costs money:

```sh
python3 tests/bench/claude_test.py riscv-debug.pdf tests/bench/claude-questions.jsonl     # then set `right` for each answer
python3 tests/bench/claude_test.py --report                                               # writes the table
```

The outputs of the tools stay in `build/compare/`. A run that was stopped goes on where it
was. `--install` takes the versions named above when
[`compare-tools.json`](../tests/bench/compare-tools.json) holds them. A tool that
is not installed is left out and named.
