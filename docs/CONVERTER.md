# The HTPD converter

`htpd` is the C++ program that turns a PDF into HTPD: a **bundle folder**
(one file per section) or, with `--single`, **one `.htpd` file**. With `--md`
it writes **one lean Markdown file** for any AI chat. This page tells how to
build it, how to use it, and what its limits are. How it works inside stands in
[`INTERNALS.md`](INTERNALS.md), the format in [`FORMAT.md`](FORMAT.md).

The same program also answers "where does the document say this?":
`htpd ask manual.pdf "question"` gives only the passages that answer a question,
and `htpd mcp` does the same for AI programs. See [`ASK.md`](ASK.md).

## What you get

```
sample.htpd/
  index.md                      start page
  log.md                        when and from which file the bundle was made
  document.md                   contents of the document, conversion notes
  sections/
    index.md                    one line per section
    0001-front-matter.md
    0002-revision-history.md
    0003-1-introduction.md
    0004-1-1-scope.md
    ...
```

A section file, shortened:

````markdown
---
type: Section
title: "2.1.1 Limits"
htpd:
  id: "sections/0008-2-1-1-limits"
  number: "2.1.1"
  level: 3
  page_start: 2
  page_end: 2
  parent: "sections/0007-2-1-supply"
  children: []
  previous: "sections/0007-2-1-supply"
  next: "sections/0009-2-2-contactor"
  source_file: "sample.pdf"
  source_sha256: "0fe9f080d96c..."
---

# Location

[ACME DC Charger Controller Reference Manual](../document.md) > [2 Electrical characteristics](0006-2-electrical-characteristics.md) > [2.1 Supply](0007-2-1-supply.md) > **2.1.1 Limits**

Source: `sample.pdf`, page 2.[^source-pdf]

# Text

<!-- page 2 -->

```text
Parameter | Min | Typ | Max | Unit
Logic supply voltage | 3.0 | 3.3 | 3.6 | V
Output current | 0 |  | 200 | A
```
````

All fields and rules are in [`FORMAT.md`](FORMAT.md).

## What you need

| | |
|---|---|
| System | Linux. Built and tested on Ubuntu 24.04 (x86-64). |
| Compiler | g++ 13 or newer. The code uses C++23 (`std::expected`, `std::format`). Ubuntu 24.04 has g++ 13. On Ubuntu 22.04 the standard g++ 11 is too old; install a newer g++ first. Clang was not tried. |
| Build tool | GNU make, or CMake 3.20 or newer. |
| PDF library | PDFium, the PDF engine of Chrome. `scripts/get_pdfium.sh` downloads it (about 4 MB). |
| For the script | bash, curl or wget, tar. |

Nothing else. No Python, no database, no other library.

Optional, for OCR: the free [Tesseract](https://github.com/tesseract-ocr/tesseract)
program (`sudo apt install tesseract-ocr`; more languages:
`tesseract-ocr-deu`, ...). The converter runs it as a program, so the build
does not need it.

## Build

### 1. Get PDFium

```sh
./scripts/get_pdfium.sh
```

This puts PDFium 157.0.8086.0 into `third_party/pdfium`. That is the
version all tests were run with. The script compares the download with a
known SHA-256 and refuses a file that differs.

The files come from <https://github.com/bblanchon/pdfium-binaries>, a
community project that compiles Google's PDFium. It is not Google itself.
PDFium reads files from unknown sources, so take a newer version from time
to time:

```sh
PDFIUM_VERSION=latest ./scripts/get_pdfium.sh
```

You can also use a PDFium you built yourself: give its folder (the one with
`include/fpdfview.h` and `lib/libpdfium.so`) as `PDFIUM_ROOT`.

### 2a. Build with make

```sh
make                 # build/htpd
make test            # builds and runs the tests
make clean
make PDFIUM_ROOT=/path/to/pdfium       # PDFium somewhere else
make CXX=g++-14                        # another compiler
```

The build puts a copy of `libpdfium.so` next to the program. `build/htpd`
and `build/libpdfium.so` belong together: to use the program somewhere
else, copy both files into the same folder.

### 2b. Or build with CMake

```sh
cmake -S . -B build-cmake                  # add -DPDFIUM_ROOT=/path/to/pdfium if needed
cmake --build build-cmake -j
ctest --test-dir build-cmake --output-on-failure
cmake --install build-cmake --prefix ~/.local     # optional: bin/htpd and lib/libpdfium.so
```

Both ways build the same sources with the same options.

## Use

```sh
htpd convert manual.pdf                  # writes the folder manual.htpd/ in the current folder
htpd convert manual.pdf --single         # writes ONE file manual.htpd, to hand to an AI chat
htpd convert manual.pdf --md             # writes ONE lean file manual.md: the fewest tokens, for any AI
htpd convert manual.pdf -o out/manual    # another output folder
htpd convert manual.pdf --force          # replace a bundle made before
htpd info manual.pdf                     # show what would be found, write nothing
```

`htpd --help` lists all options. The important ones:

| Option | What it does |
|---|---|
| `--single` | One `.htpd` file instead of a folder: reading rules for the AI, the contents, every section with its pages ([FORMAT.md](FORMAT.md) section 11). |
| `--md`, `--markdown` | One lean Markdown file instead of a folder, and the pictures of the figures in `<name>_figures/` beside it: the text with its headings, page marks and tables, and nothing else ([FORMAT.md](FORMAT.md) section 12, [The Markdown form](INTERNALS.md#the-markdown-form)). |
| `--force` | Replaces the output of an earlier conversion. Files of somebody else are never replaced, also not with `--force`. |
| `--headings auto` | Default. Uses the bookmarks of the PDF (not those of figures and tables), and adds what they leave out: numbered headings below them, and headings in the same style. Without bookmarks: a table of contents printed in the document, or the headings found in the text. |
| `--headings bookmarks` | Only the bookmarks, all of them. |
| `--headings text` | Ignores bookmarks; finds headings in the text. |
| `--headings none` | No headings: one section per page. |
| `--keep-headers` | Keeps the running headers and footers in the text. |
| `--dehyphenate` | `inter-` + `rupt` becomes `interrupt` in every paragraph, also where the document does not show the whole word (see [Words broken at the end of a line](INTERNALS.md#words-broken-at-the-end-of-a-line)). |
| `--tags auto\|on\|off` | The structure tags of a tagged PDF (headings, tables, lists, figures, page furniture), used where they agree with the page text. `auto` (default): when the PDF is tagged and the headings found without the tags are poor (see [Tagged PDFs](INTERNALS.md#tagged-pdfs)). `on`: whenever the PDF has tags. `off`: read every PDF as if it had no tags. Reading the tags costs time, see [Tagged PDFs](INTERNALS.md#tagged-pdfs). |
| `--order auto\|stored` | The order of the text of a page. `auto` (default): a page that has columns, a box or a pull quote in the middle of a sentence, a margin note, or an order that is clearly wrong (columns stored line by line, a caption stored far from its figure) is read in the order a person reads it; every other page keeps the order of the PDF, byte for byte. `stored`: always the order of the PDF. See [Reading order](INTERNALS.md#reading-order). |
| `--tables auto\|text` | How the cells of a table are found. `auto` (default): from the PDF's tags, from the lines drawn on the page (lattice) and from the text. `text`: not from the lines drawn on the page. See [Tables](INTERNALS.md#tables). |
| `--table-pages split\|join` | A table that goes on over a page break. `split` (default): one block per page. `join`: one block, with a row-level page mark (`<!-- page N -->` between two rows) where the page changes - when the columns match and the header is printed again or the table ends at the bottom and goes on at the top of the next page. Off by default: a reader that takes the page of a block from the mark above it (the reader of this project) then gives the first page for all the rows (page accuracy of the evaluation 0.640 -> 0.505), see [Tables](INTERNALS.md#tables). With `--md`, `join` is the default: there the mark stands in the row. |
| `--ocr auto\|on\|off` | Read text from pictures and scanned pages with Tesseract. `auto` (default): when it is installed. `on`: stop with an error when it is not. `off`: never. |
| `--ocr-lang <langs>` | Tesseract languages, e.g. `eng+deu` (default `eng`). Each must be installed (`tesseract --list-langs`). |
| `--figures on\|off` | Store figures (pictures and drawings) as PNG pictures in the bundle (default `on`). |
| `--figure-dpi <n>` | Resolution of the stored figures, 50 to 300 (default 120). |
| `--margin-band 0.09` | How much of the page height at the top and bottom is searched for headers and footers. Further in, only the outermost line of a page is looked at. |
| `--password <text>` | For an encrypted PDF. Other users of the computer can see the command line while the program runs. |

After a conversion the program says what it did and what it left out:

```
Converted "ACME DC Charger Controller Reference Manual"
  output folder   sample.htpd
  pages           5
  sections        14  (headings from: bookmark)
  bookmarks       13 (13 located in the page text)
  paragraphs      34
  files written   18 (30.5 kB; the PDF is 8.5 kB)
  time            0.02 s
Left out of the text:
  header/footer lines     8
      header on 4 pages: "ACME DC Charger Controller Reference Manual Rev 1.2"
      footer on 4 pages: "ACME Confidential Page 2"
  rotated characters      0
  hidden characters       0
Start reading at sample.htpd/document.md
```

Run `htpd info` first on a new kind of document. It shows the headings and
the header/footer lines the converter would take, so you see at once
whether it understands the document.

The program never deletes anything that is not its own. An output folder
that is not empty is only replaced with `--force`, and only when it holds
a bundle. A file is only replaced with `--force`, and only when this program
made it (a `.md` file is known by its second paragraph); of the folder with the
pictures only the pictures `F<n>.png` are replaced.

### Use it from your own C++ code

The command-line tool only calls two functions. A Python binding or a UI
can call the same two.

```cpp
#include <iostream>
#include "htpd/converter.hpp"

int main() {
    htpd::ConvertOptions options;
    options.input = "manual.pdf";
    options.output_dir = "manual.htpd";
    const auto report = htpd::convert(options);
    if (!report) {
        std::cerr << report.error().message << '\n';
        return 1;
    }
    std::cout << report->sections << " sections written\n";
}
```

`htpd::inspect()` analyses a PDF without writing anything. Errors come back
as values (`std::expected`); the library does not throw for a bad PDF.

## Limits (please read)

This is version 0.1. It does one job, text with structure, and it is
honest about the rest.

* **Mostly tested with English technical documents.** German, Hindi and
  Gujarati were tested (the document zoo). Hindi and Gujarati come out well
  from Word and LibreOffice; from web pages printed by Chrome and from LaTeX
  some words are split or run together, because those PDFs do not say where
  a word ends. Arabic and Hebrew (right to left) were not tested.
* **OCR needs Tesseract.** Scanned pages and words inside pictures are read
  only when the free Tesseract program is installed (see [OCR](INTERNALS.md#ocr)).
  Without it a scanned page has no text - it is kept as a picture of the
  page, which a search of the text cannot find; the converter tells you. OCR text may hold misread words, and Tesseract reads small
  or blurred text and handwriting badly; the bundle marks the pages
  (`ocr_pages`).
* **Tags are only as good as the program that wrote them.** A PDF may carry
  wrong or incomplete tags (a heading tag on a paragraph, a table with its
  cells in another order, untagged text between the cells). The checks above
  catch most of this, not all: a tag that is wrong in a way the page does not
  show (a body paragraph tagged as `H2` and short) is believed. PDFium does
  not tell the type of an artifact, so text marked as an artifact in the top or
  bottom fifth of the page is taken out whatever its type.
* **Tables are rows of text.** Cells are split by ` | `. A table the PDF draws with lines is read from
  the lines (cells over rows and columns are marked `[>]` and `[=]`); a table the tags describe is read from
  the tags; any other is read from the positions of the text. A cell that wraps onto several lines is
  joined, and a table that the PDF stores cell by cell (register field tables, ledgers whose cells are
  set in the middle of the row, datasheet tables with stacked conditions and values) is put together by
  position, when the columns are certain; otherwise the lines stay as they stand. A text-only row with
  only two cells is written as a plain paragraph, and a cell that spans several columns is not shown as
  such where the page draws no lines and has no tags. Empty cells are only marked
  when another row of the same table (on the same page) has all cells, so
  that the columns are certain. Rows set as close as the lines of a cell and without a first cell are not
  told from the rest of a cell above (see [Tables](INTERNALS.md#tables)). A name broken inside itself in a text-only table is
  joined only by the rules in [Tables](INTERNALS.md#tables) (a column edge is not known there, so "Sym" over "bol" stays two
  words). Tables whose first column wraps too (change
  histories, lists of references) can still come out as rows plus loose
  lines. A lattice grid is trusted only when it is consistent; rows whose rules the page does not draw
  (drawn in blocks) are read by the text. Always check important numbers from a table against the PDF page.
* **Figures are found by rules.** A drawing without a caption "Figure N"
  must have many shapes and little text; a small drawing without a caption
  is not stored. Charts and diagrams that are one picture are stored, but
  what they mean is only in the picture: an AI must look at it.
* **Formulas** lose their form (fractions, indices, roots). Large brackets that a formula draws in pieces are left
  out when they have no code (the notes count them).
* **Reading order** is the order in which the PDF stores the text, which is
  right for almost all PDFs, also with two columns. Only a page that is
  clearly out of order is changed (see [Reading order](INTERNALS.md#reading-order)). A page with text
  wrapped round a box, a table that runs from one column to the next, a page
  of a tagged PDF whose tags place the lines, and text from right to left keep
  the order of the PDF.
* **Headings.** Bookmarks are the best source. Without bookmarks the
  converter uses a table of contents printed in the document (its titles
  must stand alone on a line in the text), numbered headings (`2.1 Supply`)
  or headings in a larger font. A title the page hides (under a bar of a
  web page printed to PDF) cannot be found: its text joins the section
  before it. A document with neither gets one section per page; one with few
  headings still gets parts: where its running header changes, and parts
  of about 2 pages, titled by their pages.
* **Headers and footers** in a document of two or three pages are only
  removed when they stand on every page; a one-page document keeps them. A header that is different on every page and follows no pattern
  stays in the text, and so does a header printed right on top of the text
  (closer than 2.5 of its font sizes) that has no page number and is not on
  most pages. The head of a table that stands at the top of every page stays
  on every page. Everything that is removed is listed in `document.md`.
* **Words broken at the end of a line** keep their hyphen when the document does not show them whole in another
  place (about one in five of them in scientific articles): `inter-rupt`.
* **Footnotes** stay where they stand on a page of one column, so they can sit
  in the middle of a section's text; on a page of columns they are read last.
* **The bundle is not smaller than the text of the PDF.** It is organised,
  not compressed. The gain is that an AI can read 3 kB instead of 5 MB.
  When the AI gets the whole document, use `--md`: that file is smaller.
  The converter does not make any AI faster or smarter by itself; that
  depends on the reader (part B).
* **Linux only** for now.
