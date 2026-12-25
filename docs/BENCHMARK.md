# HTPD beside other tools

How good is the text that a free tool makes of a PDF, when an AI model shall
read it? This page compares HTPD with six other tools: the same articles, the
same rules, the same machine, every tool with its default settings. Where
another tool is better, the page says so.

All numbers between here and "How it was measured" are written by
`tests/bench/compare_tools.py`. None is typed by hand.

<!-- made by tests/bench/compare_tools.py: begin -->

The numbers follow: `python3 tests/bench/compare_tools.py --times` writes them here.

<!-- made by tests/bench/compare_tools.py: end -->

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
* Formulas are not judged, nor are captions, references, pictures, the columns
  of a table and the level of a heading.
* The times are those of **one machine** without a graphics card. Docling is
  much faster with one.
* Docling writes the text of a wide table cell into every column that the cell
  covers. Such words count as written twice, although they can help a reader.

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

The outputs stay in `build/compare/`. A run that was stopped goes on where it
was. `--install` takes the versions named above when
[`compare-tools.json`](../tests/bench/compare-tools.json) holds them. A tool that
is not installed is left out and named.
