# How the converter works

The steps of `htpd convert`, the rules behind each of them, and what was tested. To use the
converter you do not need this page: [`CONVERTER.md`](CONVERTER.md) is enough. The files it
writes are described in [`FORMAT.md`](FORMAT.md).

## How it works

One PDF goes through seven steps. Each step is one small file.

| Step | File | What happens |
|---|---|---|
| 1. Read | `src/pdf_reader_pdfium.cpp` | PDFium gives every character with its position, size and font, and the links of each page. Where the PDF says what glyphs mean (`/ActualText`, used for Gujarati, Hindi and other scripts whose letters are made of several glyphs), that text is taken, once. Page rotation is removed here, and a page whose text mainly runs sideways or upside down is turned, so all later steps see upright pages. This is the only file that knows PDFium. |
| 1a. Signs | `src/signs.cpp`, `src/signs_net.cpp` | Signs whose code in the PDF is wrong or missing are read from what they look like, by a small network and strict rules. The pictures are cut out in `pdf_reader_pdfium.cpp`. See [Signs with a wrong code](#signs-with-a-wrong-code). |
| 1b. OCR | `src/ocr.cpp` | Pages without a text layer and pictures without text of the PDF on them are drawn (by PDFium, in `pdf_reader_pdfium.cpp`) and read by the Tesseract program, several at a time, when it is installed. See [OCR](#ocr). |
| 1c. Figures | `src/figures.cpp`, `src/png.cpp` | The pictures and drawings of each page that are figures, with their caption; drawn by PDFium and packed as PNG (several at a time). See [Figures](#figures). |
| 1d. Tags | `src/tags.cpp` | In a tagged PDF: the structure tree and the marked-content ID of every character (read in `pdf_reader_pdfium.cpp`) tell which characters are a heading, a table cell, a list item, a figure or page furniture. See [Tagged PDFs](#tagged-pdfs). |
| 2. Lines | `src/layout.cpp` | Characters become lines. Wide gaps are marked (table columns); raised and lowered numbers stay raised (2³¹). |
| 2b. Styles | `src/styles.cpp` | The style sheet: every line into a style, the styles into roles (body, headings, captions, table text, code, header/footer, footnote), and the producer of the PDF. See [Styles and producers](#styles-and-producers). |
| 3. Headers and footers | `src/furniture.cpp` | Lines that repeat at the page edge on many pages are taken out and reported (in a document of two or three pages: on every page; a header of the left pages only, or of the right pages only: on many of those). A running header is set apart from the text: a line that stands right on top of the text below it (closer than 2.5 of its font sizes) stays in the text - a heading or the header row of a table at the top of the page - unless it holds the number of its page or stands on almost every page. See [Headers and footers](#headers-and-footers). |
| 3. Words | `src/words.cpp` | The words that stand whole in a line: they tell which words are only broken at the end of a line. Used where lines are joined, in 3a, 3b and 5. See [Words broken at the end of a line](#words-broken-at-the-end-of-a-line). |
| 3a. Ruled tables | `src/tables.cpp` | Tables drawn with lines: the cells the rules make, spans, stacked values, names broken in a cell. See [Tables](#tables). The rules of a page come from `src/pdf_reader_pdfium.cpp`. |
| 3b. Columns | `src/columns.cpp` | A table set tight (LaTeX, web pages, slides) has column gaps narrower than two font sizes. Its rows leave the same strips of the page free; the spaces on those strips become column gaps, also in the header row, and so does every space of its rows wider than 1.2 font sizes. Running text crosses the strips and is left alone. |
| 3b. Stored order | `src/tables.cpp` | A table stored cell by cell: the order of the lines tells which of them are one cell and where a row begins. See [Tables](#tables). |
| 3c. Reading order | `src/order.cpp` | Pages with columns, boxes, pull quotes, margin notes or a stored order that is clearly wrong are put into reading order (XY-cut into blocks). See [Reading order](#reading-order). A page in good order is not touched. |
| 4. Headings | `src/headings.cpp` | From the bookmarks of the PDF (each found as its heading line on its page - the line in the largest font, so not a running header with the same words - or at the top of the next page; a bookmark of a figure or a table whose caption stands in the text starts no section, because the text after it goes on with the section before, unless half of the bookmarks or more are captions). Where the bookmarks leave headings out, the text adds them: numbered ones below the number of a bookmark, and, below the first of them, all headings in a style that three bookmarks or more lead to (but not the title of the printed table of contents, and not one that comes three times or more: that is a label). Or from a table of contents printed in the document, whose titles are looked for in the text after it, in order (also when the text shows them without their number); or from the text: section numbers (also `1 | Introduction`, and `Register 30.2.43: ...`, one level below its section), font size, bold, another font, and a heading style of the style sheet (a colour or a weight of its own, before text or before long text in small print such as an abstract; words in italics that fill a line inside a sentence are none). A numbered cell of a table row (another cell beside it on its line) is no heading, nor is a numbered entry of the list of references at the end of the document, nor, without a number, a piece of a reference (a web address, a DOI, a `]` that the line does not open). Large titles in a smaller style than the numbered headings, used three times or more, are headings one level below them. |
| 4b. Structure | `src/structure.cpp` | For documents with few headings: a running header that changes starts a section with its text as title. Text longer than a few pages is cut into parts of about 2 pages, where a sentence ends (FORMAT.md 3.3). |
| 5. Sections | `src/sections.cpp` | The text is cut at the headings. Lines become paragraphs, table rows (wrapped cells and tables stored cell by cell are put together) and code blocks. The tree of sections is built. |
| 6. Links | `src/links.cpp` | The links of the pages become links from section to section. |
| 7. Write | `src/bundle_writer.cpp` | The files of the bundle, or the single file, are written. |
| 7. Write (`--md`) | `src/contents.cpp`, `src/markdown_writer.cpp` | The Markdown form: first the printed lists of contents, whose titles stand in the text anyway, are left out; then the text is written with the fewest signs. |

`src/converter.cpp` runs the steps. `cli/main.cpp` is the command-line
tool, a thin layer on top. `src/text.cpp` and `src/sha256.cpp` are helpers.

The source tree:

```
include/htpd/     the headers (the public one is converter.hpp)
src/              the converter library
cli/main.cpp      the command-line tool
tests/            test_main.cpp, test_ask.cpp, small test PDFs in tests/data, the stress test in tests/stress,
                  the document zoo in tests/zoo, the benchmark in tests/bench
scripts/          get_pdfium.sh
docs/FORMAT.md    the format
docs/CONVERTER.md this page
docs/ASK.md       htpd ask and htpd mcp, and the files they are made of
examples/         a converted bundle to look at
```

## OCR

A page with (almost) no text that shows something is a scan - or a page
whose letters are drawn as shapes (a web page printed to PDF): the converter
draws it at 300 dpi and Tesseract reads all of it. On a page that has text,
each picture larger than about 2 x 0.5 cm is read when no text of the PDF
lies on it (a scan with a hidden text layer is not read twice). Several
Tesseract processes run at the same time, one per CPU core. Rules:

* A word Tesseract is not sure of (confidence below 60) is left out, not
  guessed; the notes count them. In a line it reads well (7 of 10 words
  sure) a word with confidence 30 or more is kept when it has the form of a
  real word (`GB`, `eMMC`, `HVSW1_2_OUT`, not `PLMUuy`).
* The mark of a list item - a small dot, ring or square before the words,
  which OCR reads as "e", "o" or not at all - becomes `•`, `◦` or `▪`, and
  each item its own paragraph.
* Text of the PDF always wins: an OCR line that lies on text of the PDF is
  dropped.
* Text read from a picture on a page with text is the content of a figure:
  it is never taken for a heading, and never split into table columns.
* On a scanned page the size of a line comes from the height of its
  letters ("Pin" reaches higher than "on", "type" lower), and bold from the
  width of its strokes. A short line clearly larger or bold is a heading;
  the rest of a wrapped table cell (starting in lower case) and a row of a
  table are not. Text read from a picture on a page with text never is.
* The pages that hold OCR text are listed per section (`ocr_pages`).
* Without Tesseract such a page is not lost: it is stored as a picture of
  the whole page (a figure "Page N: picture of the whole page"), so an AI
  that sees pictures can still read it. Only a search of the text cannot.

Speed: about 1-3 s per scanned page per core. Pictures on normal pages
cost little; the 5600-page i.MX 93 manual, with 41 pictures read, takes
about 12 s more on two cores.

## Figures

Pictures (photos, screenshots, scanned diagrams) and drawings made of lines
and shapes (block diagrams, timing diagrams, charts, register layouts) are
stored as PNG pictures at their place in the text, with their caption and
page (FORMAT.md 4.5). The converter draws the region of the figure with
PDFium at 120 dpi (`--figure-dpi`) and packs it as PNG itself, on all cores;
no library is added. A drawing counts as a figure when a caption "Figure N"
stands next to it, or when it has many shapes and little text; a caption
"Table N", table rows, rules across its whole width, or a frame around code
make it a table or a listing instead. Icons, logos in the page margin and
frames or backgrounds over the whole page are left out. Each "Figure N"
caption gives one figure, and its caption is that line (with the next line
when it holds only the number). `--figures off` stores none.

A picture the PDF shows on many pages (a logo, a repeated photo) is drawn,
stored and read by OCR once: the later figures point at the first one. A
1000-page sample with one picture per page, seven different ones, converts
in 12 s into a file of 1.5 MB.

## Tagged PDFs

Word, LibreOffice, InDesign, Chrome and others write the structure of the
document into the PDF (a "tagged PDF"): which text is a heading of which
level, which is a cell of which table, a list item, a figure with its
caption, or page furniture. The converter reads this tree with PDFium and
uses it where it can be trusted. What it gives (FORMAT.md 4.6):

* `H`, `H1`-`H6`: headings with their level (`heading_from: tags`), when the
  PDF has no usable bookmarks and the tags name at least as many headings as
  a printed table of contents or numbered headings in the text show. With
  bookmarks the bookmarks stay the source.
* `Table`: the rows with every cell exact, also cells of several lines and
  cells the page shows far apart; a cell over several columns or rows has
  `[>]` or `[=]` after its text and the cells it covers are empty.
* `L`/`LI`: every list item is one paragraph.
* `Figure` and `Caption`: one figure with its caption.
* `Artifact` text at the top or bottom of a page: taken out, listed as
  removed header/footer lines.

Trust, checked per element and per page: all the text an element names must
be on its page; its characters must stand together in the order the PDF
stores them; the cells of a table must lie in the order of the page, with
nothing untagged or tagged otherwise on the table; a heading tag on a long
paragraph is no heading. An element that fails is read by the ordinary rules,
so the result is what a PDF without tags gives, and the notes count these
(`Left to the ordinary rules ...`). Text that is not tagged is never dropped.
A PDF without tags gives exactly the same file as before.

Cost and gain (`tests/bench`, `tests/zoo`):

* What it costs: PDFium builds the tree of one page from the structure of
  the whole document, so one call of `FPDF_StructTree_GetForPage` costs about
  0.5 to 1.5 ms per page and grows faster than the document does. A Word
  datasheet repeated to 41, 81, 161 and 321 pages (dense tags, 100 elements
  per page) converts in 0.056, 0.105, 0.216 and 0.433 s with `--tags off` and
  in 0.124, 0.284, 0.639 and 1.849 s with `--tags on`. That call is about
  three quarters of the added time (counted in instructions); walking the tree and the checks of
  `src/tags.cpp` are about a sixth. The marks of the characters cost nothing
  measurable. PDFium offers no cheaper way to read the tree, so the tree
  costs more than 5 % of the conversion time of every tagged PDF tried (2 to
  5 ms more for the 3-page documents of the zoo, which convert in 5 to 8 ms). A PDF without tags is
  not slower, and neither is a tagged PDF with `--tags off`.
* So the default `--tags auto` reads the tags only where they pay for
  themselves: where the headings found without them are poor. A tagged PDF
  is converted once without its tags (headings from the bookmarks, a printed
  contents, the style sheet and the text). When these headings are **poor** -
  none, fewer than 2 + one for every 15 pages (one for a document of one or
  two pages), or all on one level in a text of more than 1.5 pages per heading
  - the PDF is converted again with its tags, at any page count. When they
  are good, the tags are not read, and the notes say so (`its structure tags
  were not read (it has bookmarks, which give the headings)` or `(the headings
  found without them are good)`) and name `--tags on`. The first conversion
  costs about as much as `--tags off`; it is thrown away when the second one
  is made. Measured on a generated Word-like PDF of 320 pages with 40
  elements a page and no bookmarks (`tests/bench/make_long_tagged.py`, best
  of 5): headings set like body text (`long-tagged-flat`): `--tags off`
  0.100 s and 40 sections, `--tags on` 0.363 s and 360, `auto` 0.463 s and 360
  (the gate found the headings poor and paid for the first conversion as
  well: +0.36 s, 9 times the sections); headings set bold and larger
  (`long-tagged-styled`): `off` 0.103 s, `on` 0.359 s, `auto` 0.105 s - the
  same 360 sections as `on`, without its 0.25 s. Until S2 a PDF of more than
  200 pages was never read in `auto`, and one with bookmarks never.
* Tags also give the document a title when the PDF has none (the `Title`
  element, after the `/Title` of the PDF and before the title printed on the
  first page), and, with bookmarks that stop early, the deeper headings of
  the tags: a tag heading below a bookmark that is a tag heading itself, with
  a smaller tag level, is added one level below it - but only when the style
  of its text is a heading style of the document as well (see "Styles and
  producers").
* What it gives: on Word exports without bookmarks whose headings look like
  body text, the headings found go from 0 of 6 documents to all 6 (3, 1, 1,
  1, 2 and 2 sections become 16, 4, 5, 4, 12 and 9); the table rows of the
  zoo document "datasheet" 0.81 to 0.88. With `--tags on`, tagged documents
  that have bookmarks gain too: a running header and a page number on a
  one-page document are taken out (the noise in the text of such a document
  falls from 0.12 to 0.03).

## Tables

Four ways to know where the cells of a table are, tried in this order (`src/tables.cpp`, with
`src/columns.cpp` and `src/sections.cpp`). Where none is certain, the lines stay as they stand: no text is
moved into a cell it does not stand in, none is left out.

| Method | Evidence | What it gives |
|---|---|---|
| Tags | the structure tree of a tagged PDF (see [Tagged PDFs](#tagged-pdfs)) | every cell exactly, spans |
| Lattice | the lines drawn on the page: horizontal and vertical rules, and thin filled bars (how Word and LibreOffice draw borders) | the cells are the boxes the lines make, also cells over several columns or rows (`[>]`, `[=]`, as for tags) |
| Stored order | the order in which the PDF stores the lines of a table: cell by cell, row by row | rows and cells of a table without lines whose cells wrap |
| Stream | the positions of the text: columns from the strips the rows leave free, rows from bands across the page | rows and cells of a table without lines |

**Lattice** takes the rules of a page, joins those that lie on one line, finds the grid they make and the
cells (a box without the line between two atoms is one cell, so a cell can span). The words go into the cell
their middle lies in. The grid is used only when it is consistent, otherwise the page is left to the
stream method: every cell is a rectangle, no word crosses a line of the grid, at least 40 % of the cells hold
text and two rows have two cells with text (a chart with grid lines, a frame round a paragraph and a page
border are no tables); no cell of four lines or more shares its row with another such cell (rows whose
rules the page does not draw: the lines are read by the text); and every line lies in the table as a whole
or outside it. In a cell, the lines are joined with a space - except where a name is broken inside itself
because the column is too narrow ("LCD_P2" over "4", "US-GAAP" over "-1010", "($1,433,600." over "00)"):
there the geometry decides, since the line before is one word that reaches the right limit of the cell.
Values stacked in a cell - two cells of a row with a number on each of their lines, the other tall cells
with as many lines at the same heights ("Level 1..4 falling | 2.62 | 2.70 | 2.78") - become one row per line.
`--tables text` switches the lattice method off.

**Stored order** (`find_stored_tables`, no tags, no lines): most programs write a table one cell after the other. The
lines of a cell follow each other downwards, the next cell stands to the right, a row begins to the left of the last
cell and below the row before. So the order of the lines tells a cell of several lines from several rows, which their
positions do not when all lines have the same distance (most tables of scientific articles). The step reads a run of
lines that goes on like that, takes the places between the columns from the spaces between the cells and from the wide
spaces inside them (the places most rows agree on, and no more words stand across), and accepts the table when all of
it is true: a cell begins back up beside one of several lines, or a
cell of several lines follows one that stands in the middle beside it (else the lines may be stored line by line, and
the order says nothing), three rows or more fill three columns or
more, at most one row in five does not keep to the columns, and every line of the run is in a row. Titles above the
first cell of a row and rows stored as one block (column by column) are taken apart, but not a block with running
text in two cells: the columns of a page. Otherwise the lines stay as they are for the stream method. On 427 articles
with the tables of their publisher this step, with the one for columns set tight (below), raised the cells in the right
row from 85.7 % to 93.8 %, and the tables with at least 90 % of their cells from 64.0 % to 79.4 %.

**Stream** (no tags, no lines): `src/columns.cpp` finds the columns from the strips the rows leave free - also
through one or two lines between the rows that keep to the columns (the rest of a wrapped cell); a line of
another size or weight between two tables (a heading) or text across a strip ends the block. In the rows it found, a
space wider than 1.2 font sizes is a column gap as well, also where another row crosses the strip: of the spaces
that wide which the strips had not found, 1,119 stood between two cells and 2 inside one (340 articles with the
tables of their publisher).
`mark_row_continuations` (`src/tables.cpp`) then decides, for the lines with nothing in the first column, which
are the rest of cells (`Line::continues` 1: of the row above, 2: of the row below). All of it is needed: the
first column is filled in at least half of the lines that have cells (and in three), the rows are set apart
(two steps wider than 1.3 times the step between lines of a cell), no piece is a number, the line stands as
near its row as the lines of a cell do, and under the header row it keeps to the columns the header fills
(the second line of a header over two levels does not). A table whose rows stand as close as the lines of a
cell is not joined this way; the older rule of `sections.cpp` (a line right under a row that starts in a column
after the first) still applies. `sections.cpp` puts the pieces into the cells of the row.

**Tables over pages** are written one block per page, each under its page mark. `--table-pages join` writes one block
with a row-level page mark between two rows (FORMAT.md 4.2); the parts must be on consecutive pages with the same number
of columns at the same left edge, and the next part begins with the header again (compared with the first row of the
table; the header is kept as a row) or the table ends at the bottom of a page and goes on at the top of the next. It is
off by default because a reader that does not know the mark takes the page of the whole block from the mark above its
first row.

**Monospace** text is table text when it is a table: four lines or more one under the other with two or more sure
gaps whose places the lines share (`monospace_table_rows`); a listing is code.

**Joining the lines of a cell** (all methods): a space, except where the next line certainly continues the
last word: the first part ends with `_` or `/`; the next starts with `_` or is a lone `)`; a short number
follows a name that has letters and digits or `_` ("LCD_P2" + "4"; two numbers one under the other are not a
name); a code in capitals breaks at its hyphen ("US-GAAP" + "-1010"); an amount is completed ("($1,433,600."
+ "00)", "$1,433," + "600.00"); two halves of a name with `_` in lower case or in capitals ("CAN_FD_CONT" +
"ROL_STATUS" - but not "SPI_CLK" + "SPI_MISO", two names that start alike); a rest of at most three letters
under a word as wide as its column ("DEFAU" + "LT"). Never a character is invented, and only one is ever
dropped: the hyphen of a word that nothing but the end of the line breaks (see "Words broken at the end of a
line").

## Styles and producers

**The style sheet** (`src/styles.cpp`). Before headers, footers and headings
are looked for, every line is put into a style: font, size (half points),
weight, italic and fill colour. For each style the converter counts how much
of the text it holds, how often it starts a block of lines, stands alone
(a block of at most 3 lines and 20 words that ends without a full stop),
is followed by body text, carries a section number or the word "Figure" or
"Table", and where on the page it stands. The styles get a role:

| Role | Rule |
|---|---|
| body | the style with the most text (not code, not at the page edge) |
| code | the font is monospace (measured, see AGENTS.md) |
| header/footer | at least 90 % of its lines are in the top or bottom band, on 3 pages or more, and smaller than the body |
| footnote | smaller than the body, 70 % of its lines in the lower third of the page |
| caption | at least 60 % of its lines start "Figure N", "Fig. N", "Table N" (not in the body style) |
| table text | at least 60 % of its lines are rows of a table |
| heading 1, 2, ... | rare (at most 12 % of the text), 3 blocks or more on 2 pages or more (2 blocks in a document of 3 pages or less), at least 90 % short, 80 % ending without a full stop, 80 % followed by body, table or code text or by another heading style; in the size of the body, also one block more than the minimum, each directly before body text. Levels: larger first, then bold, then, for two styles of one size and weight, the one that stands before the other, or has the smaller section depth |

The notes of every bundle list the roles found, one line each (`heading 2:
Verdana 15 pt #0091BD, 49 lines`, FORMAT.md section 3.2).

The roles are used only where they make a decision more certain; where the
style sheet is unsure, today's rules decide, and every heading found without
it is still found:

* **Headings.** A line in a heading style that the size rule does not take
  (the same size as the text, set apart by colour, weight, font or italic) is
  a heading; its level is one below the nearest larger heading style. A line
  that starts like a caption is never promoted.
* **Headers and footers.** A small style that stands in one slot of the band
  on at least 70 % of the pages with text (4 pages or more, one line a page)
  is page furniture although its text changes from page to page (a chapter
  title). A style larger than the body is a title, as on slides, and stays.
* **Tags.** The deeper tag headings under bookmarks (see [Tagged PDFs](#tagged-pdfs)).

**Producers.** The Producer and Creator entries of the PDF tell which program
made it: Word, LibreOffice, LaTeX (pdfTeX, XeTeX, LuaTeX), Chrome/Skia (web
pages, Confluence), wkhtmltopdf, InDesign; anything else is "other" and
unknown (no entry) is "unknown" - those get the general rules only. The notes
say it (`Made by: Skia/PDF m153, read as Chrome/Skia.`). The habits used:

* **Chrome/Skia**: its print template puts the date and time before the title
  above every page and the page count (`n/N`, with an address in front of it
  when Chrome writes one) below. When the topmost line of every page starts
  with the same date and time, it is taken out as a header; when the lowest
  line of every page is `n/N` with n the number of the page and N the number
  of pages, it is a footer - also in a document of one or two pages, where
  nothing repeats three times. They are listed in the notes like any removed
  header or footer. (On the bench: the 1-page German, Hindi and Gujarati web
  pages of the zoo.)
* **LaTeX**: a chapter is set as the line `Chapter 3` (or `Appendix A`) with
  its title in a larger size on the next line. With a LaTeX producer the two
  lines are one heading, `Chapter 3 Results`, number 3, level 1. Not shown on
  the bench of this machine, which has no LaTeX: tested with a PDF made for
  it (`tests/data/latex_chapters.pdf`); the zoo makes LaTeX books where
  `xelatex` is installed.
* **Word / LibreOffice**: no habit of its own. Their heading styles show in
  the style sheet and, where the PDF is tagged, in the tags (the gate above).

Cost and gain (`tests/bench`, 57 documents, best of 5, converter before S2 and
after on the same machine): total time 3.17 s to 3.22 s (+1.4 %; the style
sheet is one pass over the lines), total size +0.2 % (the notes: about 300
bytes a bundle), text, headings, table rows and figures of the public documents
unchanged, eval (test and tune split) unchanged question by question. What it
gives: a document whose headings differ from the text only by colour or
weight goes from 2 sections to 12 (`tests/data/styles_weight.pdf`), a LaTeX
chapter is one heading, the date, title, address and `1/1` that Chrome
prints on a one-page web page leave the text (`german-web`: words in order
84.0 % to 91.7 %). One cost in the bench numbers is a measuring effect: the
Hindi and Gujarati web pages show 6 more "lost words", the date and time of
the removed Chrome header, which `pdftotext` mixes into another line and the
bench cannot take out of the PDF page; the removed header is listed in the
notes with its text.

## Headers and footers

What stands at the edge of many pages costs tokens on every page and tells nothing new. What is taken out wrongly is lost,
so a line must show that it is a header or a footer (`src/furniture.cpp`):

* **At the edge.** Lines at one height in the top or bottom 9 % of the pages (`--margin-band`), on 40 % of them or more,
  with the same words, the same beginning or end, or a page number.
* **Further in.** Where the margins are wide, the page number and the header stand further in: the standard LaTeX classes
  print them at 11 to 13 % of the height. Only the outermost row of a page is looked at, with all the text at its height, up
  to 18 % of the height, and it must show more: numbers that grow with the pages, on half of them; or the very same words at
  one height on 60 % of the pages; or a title beside one that changes from chapter to chapter. A page number that stands
  alone may stand anywhere below the text. A row that is known from the other pages is taken out on a turned page too.
* **Set apart.** A line closer than 2.5 of its letter sizes to the text belongs to the text: a heading, or the head of a
  table at the top of the page. Not so a page number, a text on 90 % of the pages, or the very same words on two thirds of
  ten pages or more.
* **What repeats and still is text.** The head of a table that stands at the top of every page: on four of five of its
  pages, rows with the same columns follow. "Question 5" on page 5 of an exam. "Order number | 4711" and "Class | B" on the
  pages of a form: the words change from page to page, or take turns.

Of 362 manuals, reports and papers from the web, 66 kept such lines on many pages before the second of these rules; it takes
out 4,800 lines more.

## Reading order

The converter keeps the order in which the PDF stores the text: that is the reading order of almost every PDF, also
with two columns. `src/order.cpp` (step 3c, after the tables and before the headings) changes it on a page only
where the page itself shows that the stored order is not the order a person reads. The rest stays as it is, byte for
byte: a page of one column in good order, two columns stored column by column, a table stored cell by cell, a page of a
tagged PDF whose lines the tags place, a scanned page, text from right to left.

**Blocks.** The page is cut by an XY-cut: at the widest strip that no text crosses, down (columns) and across (bands),
again and again in each part. Columns win over bands unless a band is far wider than the gutter (two paragraphs that
happen to end at the same height are no bands). The parts are blocks; every block of a tree knows whether it lies
above, below or beside the others. A table, a listing (monospace text) and a framed or shaded area that holds two
lines or more (a box, found from the shapes the page draws) are blocks of their own: no cut goes through them. The place
of a figure, the words drawn inside a figure (the labels of a diagram) and signs from a symbol font (icons) are no
part of the cut: each stays at the line before it in the PDF.

**What is changed**, each by a rule of its own:

| Where the PDF is clearly wrong | What is done |
|---|---|
| Columns stored line by line (the left line, the right line, ...), or in no order | each column is read to its end, left before right. A line that holds the text of two columns (the PDF stores the two lines one after the other) is cut at its gap into its two lines (`Line` pieces; the notes count them). Only where the page shows columns of running text: every column of at least three lines, four words or more to a line, lines nearly as wide as the column. Short cells are a table: a table is never cut. |
| A box, a caption or a figure stored far from its place (one or two small stretches that, taken out, leave every column in one piece) | it goes to its place on the page |
| Two blocks of text (two lines or more, one of them eight words or more) stored the wrong way round in a stack | read from the top down. A heading, a number or an icon that the PDF stores a little off stays where it is |
| A box, a pull quote or another block that stands in the middle of a sentence (the block above ends without a full stop, the block below starts in lower case) | the paragraph is read to its end, the block after it; the paragraph is one paragraph (`Line::joined`). A box between two sentences stays where it is: it cannot be told from a box between two paragraphs |
| Notes in the margin: a narrow column of smaller text beside running text | each note after the paragraph beside it |
| Footnotes (the style sheet's footnote role) on a page of columns | at the end of the page, so that a paragraph that runs from the first column to the second is not cut by the footnote |

**Safety.** A change that none of the rules above explains is not made. A page is left as it is when it holds text read
by OCR, lines placed by the PDF's tags, text from right to left (Hebrew, Arabic), fewer than 6 or more than 2500 lines.
The cells of a table stored column by column or cell by cell are put together by position later (`src/sections.cpp`),
which needs the PDF's order, so columns that hold a table or a listing are left alone. No line is lost or written
twice: the new order is checked against the old before it is used. `--order stored` switches all of it off.

**Not done.** Text that wraps round a box is cut where the box stands, but a box that touches its text with no free
strip is kept in the same block (the box is then read after the lines beside it, not after the paragraph); a line that
holds two columns of different sizes is cut into pieces that take the size of the whole line; the order of the columns
of a page the PDF stores right column first is the PDF's (no guess about the reading direction); a table that runs from
one column to the next is two tables.

**Over the end of a column or a page.** Articles put their tables and figures at the top or the bottom of a page, often in
the middle of a paragraph. `join_over_breaks` puts the paragraph together after the pages are in order: what stands between
its two parts on the new page or column goes behind its end, what stands below the first part on its own page goes before
its beginning. Page marks stay right, because no line leaves its page. It is done only where the sentence clearly goes on:
the first part ends without a full stop, its last line is full (the next word had no room in it), the next running text
(judged by its size) begins a block in lower case, and no heading stands between. On the 100 `articles` of
`tests/bench/articles.list` 96 % of the paragraphs stand in one piece, 92 % before; 64 articles are better, none is worse.
In the 14 manuals of `eval/docs.list` that are not kept for the last test it happens 32 times, each time rightly.

Cost and gain (`tests/bench`, the 95 documents of the public sets `data`, `eval`, `zoo` and `tables`, best of 5, converter
before and after on the same machine, two runs each): total conversion time 5.05 s and 4.92 s before, 4.82 s and 4.92 s
after (the difference between two runs of one build is as large as the difference between the builds); total size
+186 bytes (6,540,584 to 6,540,770: the one note line of the only document that is re-ordered). Of these 95 documents
94 give the same file as before, byte for byte except the time of the conversion: the manuals of the evaluation, the
zoo (also its six two-column Word documents) and the tables. The only one that changes is `tests/data/reading_order.pdf`,
made for this step. The evaluation (test and tune split) is the same question by question. What it gives
(`tests/bench/make_layouts.py`, 34 PDFs of 36 pages whose reading order is known, each also with the text stored in another order,
and `reading_order.pdf`): words in reading order 10 371 of 12 302 to 12 300, words that are in the file but not in their
place 1 931 to 2, pages in perfect order 14 of 36 to 35, paragraphs found whole 219 of 305 to 298, paragraphs split 85 to
7 (details in `tests/bench/README.md`). The cost is not measurable and the gain is clear, so the step is on by default;
`--order stored` is the way out.

## Signs with a wrong code

A person sees `5.0 ± 0.3 μm at 20 °C`; the PDF says `5.0 6 0.3 mm at 20 C`. Such PDFs are common in science: the
publisher prints `±`, `μ`, `°`, `≤`, `−` and Greek letters with small fonts of their own, and the list that tells a
program what their characters mean is wrong or missing. Every program that reads the codes gets the wrong value.

HTPD looks at the drawn character (step 1a, `src/signs.cpp`). A small neural network, part of the program, says how
likely the picture shows each of 257 characters. It needs no download, no graphics card and no internet. Fixed rules
decide:

* Only signs and Greek letters are written (`kSigns` in `include/htpd/signs.hpp`), never a Latin letter or a digit.
* The sign must be at least 80 % likely, and the character that the PDF says, with all that look like it, at most 2 %.
  Characters that look nearly the same (`x` and `×`, `v` and `ν`) are never changed into each other.
* Where the PDF has no code, 60 % is enough: there is nothing right to lose.
* A letter that is impossible and whose place in the font Symbol holds a Greek letter needs only 25 % for that one.
* A private code (Word stores the characters of Symbol so: `±` as U+F0B1) is read only as the sign that Symbol has
  there, when the picture can show it. Icons and the parts of tall brackets have private codes too: they stay as they are.
* Nothing is changed in a font of text: one that shows a word (three letters or digits side by side, not all the same)
  or 20 different characters on a page, or one letter or digit that is what the PDF says and that no sign looks like.
* A page made to be slow is not looked at to its end: the limit is ten times what any page of 180 articles needs.
* Every change is judged by its own picture, and the conversion notes list all of them (FORMAT.md 7).

Measured on the 165 scientific articles of `tests/bench/articles.list`: 84 % of the signs in the publishers' texts were
in the files before this step, 98 % are with it. On 220 other articles, which the network never saw, 90 of 93 different
signs with a wrong code are read right, 3 stay as they were, and none became a wrong sign.

**Not done.** Letters and digits without a code are not guessed (a font whose text is all broken needs OCR); large
brackets and roots of formulas that are drawn in pieces stay unread; a single wrong sign in a font of text stays as it is.
What a page shows of a font counts for that page and the ones after it, not for the ones before.
How the network was trained, on what, and how to do it again: [`model/README.md`](../model/README.md).

## Where a paragraph begins

Most journals and many books print no space between their paragraphs: only the first line of each is set in. A list of
literature or of the bits of a register looks alike, but there the first line stands at the edge and the later ones are
set in. One line alone does not tell which of the two it is, the lines around all the set-in lines of the section do
(`first_lines_are_set_in` in `src/sections.cpp`): the text of a paragraph goes on at the edge in the middle of a
sentence, while an entry goes on at the set-in line and has ended before the next line at the edge. Where the section
speaks clearly for paragraphs, a new one begins at every set-in line that follows the end of a sentence. Everything else
stays in one piece: a formula in a sentence, text that runs round a picture, a line that is set in by less than 0.6 or more
than 4 letter sizes.

Measured on the 100 `articles` of `tests/bench/articles.list`: 85 % of the paragraphs of the publishers' texts are a
paragraph of their own in the file, 34 % before (together with the paragraphs that a table cuts, see "Over the end of a
column or a page" above). No article is worse.

## Words broken at the end of a line

"inter-" at the end of a line and "rupt" on the next one are one word. "well-" and "known" are two, with a hyphen
between them. The lines look the same, but the rest of the document often tells (`src/words.cpp`): the hyphen is left
out when "interrupt" stands whole inside a line somewhere, and "inter-rupt" stands inside no line. In every other case
it stays. The rule holds for paragraphs and for the cells of tables. A capital or a digit beside the hyphen ("RS-" /
"485") and a page break between the two parts leave everything as it is. The titles of sections are always joined.

Measured on the 100 `articles` of `tests/bench/articles.list`, against the text of their publishers: of the words that
only the end of a line breaks, 78 % are whole now (none was before). None of the 539 words that the publisher always
writes with a hyphen has lost it. In 11 places a word that the article writes in both ways ("co-transporter",
"cotransporter") is whole now. In the 65 articles that are only measured, 81 % of the paragraphs stand in one piece,
75 % before.

**Not done.** A word that the document shows only broken keeps its hyphen: without a dictionary nothing tells that it
is one word. (The reader finds it in both forms.) So does a word in a table that is read from the tags of the PDF.

## The Markdown form

`--md` is for the case that the AI gets the whole document. The single `.htpd` file repeats what a tool needs (fields,
paths, contents, links) and holds the pictures as text; in a chat all of that is paid for in tokens. The Markdown form
(FORMAT.md section 12) holds the text, the headings, a mark for each page and the tables. It is the same document: the
steps up to 6 are the same, only the writing differs.

**What it costs**, against the plain text of the PDF (`pdftotext`), which has no headings, no tables and no page marks.
Below 1.00 the file needs fewer tokens than that text. "Words and signs" is `count_tokens` of the reader, the rough count of this
project; the options were `--figures off --ocr off`, so that both sides hold the same text (with both on, the words read from
pictures come on top: median 0.90 for the manuals and 1.04 for the articles).

| Documents | words and signs: median | worst | characters: median | worst |
|---|---:|---:|---:|---:|
| 16 public manuals (`eval/docs`) | 0.87 | 1.11 | 0.92 | 1.00 |
| 100 `articles` | 1.02 | 1.21 | 1.00 | 1.12 |
| 65 `articles-test`, only measured | 1.02 | 1.10 | 0.99 | 1.03 |

Counted by a real model (Claude Haiku, the whole file as it comes from `htpd convert --md`):

| Document | Pages | plain text | `--md` | share |
|---|---:|---:|---:|---:|
| RISC-V Debug Specification | 119 | 98,542 | 83,035 | 0.84 |
| Arm AAELF64 | 45 | 39,213 | 36,848 | 0.94 |
| the article in the middle of the 100 (PMC9740011) | 9 | 18,852 | 18,631 | 0.99 |

A manual gains most from its printed contents (the dots alone are up to a quarter of the words and signs of the plain text) and
from the headers and footers. The worst manual is `wishbone`: its drawings are set letter by letter ("D A T _ I"), and `pdftotext`
joins the letters. The worst article has one page with 300 words and signs, of which the paragraph at the top is a sixth.

**Nothing is lost.** `tests/bench/check_markdown.py` compares the two files word by word, sign by sign and page by page: on
the 16 manuals, the 165 articles and the 26 PDFs of `tests/data` (2.6 million words and signs) nothing is missing but what FORMAT.md
section 12 leaves out - entries of printed contents, each of them found as a heading or caption of the file; a paragraph
that repeats its heading; the head of a table printed again on the next page - and nothing is added. An independent
reader of GitHub Markdown (`marked`) read all 1,755 tables of the 181 manuals and articles as they were meant.

**Time**: as `--single`, and less when the document has figures (no picture is turned into text).

## What was tested

* **312 automatic tests** (`make test`). Most build their input in memory.
  The others convert small PDFs in `tests/data` through the real PDF
  library: rotated pages, scaled fonts, text spaced only by kerning,
  two columns, code listings, fonts whose names lie about their widths,
  scanned pages, figures, `/ActualText`, and tagged PDFs written by hand
  (`tagged.pdf`: headings set in the body font, a table with a cell of three
  lines, a cell the tags leave out, cells over two columns and two rows, a
  list, a drawing with a caption, a header that changes on every page;
  `tagged_disagree.pdf`: tags that do not fit the page, which must be read as
  if they were not there).
* **The document zoo** (`tests/zoo`). The same documents - a datasheet, a
  manual, a report, and short ones in German, Hindi and Gujarati - are made
  into PDFs by the programs real documents come from: Word export
  (LibreOffice), LaTeX (with and without bookmarks, two columns, a book), web pages
  printed by Chromium and wkhtmltopdf, slide decks, scans (straight and
  turned, with noise), pages whose letters are drawn as shapes, and tagged
  Word exports (`word-tagged`: no bookmarks, so only the tags say what a
  heading is; `word-hf`: with a running header and a footer with the page
  number). As the
  text of every document is known, `run_zoo.py` measures each `.htpd` file:
  how much of the text it holds in order, how much else, which headings and
  table rows it found.

  ```sh
  python3 tests/zoo/make_zoo.py build/zoo
  PYTHONPATH=reader python3 tests/zoo/run_zoo.py build/zoo [--show manual-scan]
  ```

  Over the 33 English PDFs: 99 % of the text in order, 96 % of the
  headings (the scans and shape-letter pages: 86 %), 89 % of the table rows
  exact (on scans OCR misreads some numbers: always check a value from a scan
  against the page). Hindi and Gujarati from Word: 91 % and 99 % of the text.
* **The benchmark** (`tests/bench`). `run_bench.py` converts every PDF of a folder
  (your own in `private/bench/`, the five public manuals of the evaluation, the zoo, the
  small test PDFs) and compares each `.htpd` file with its PDF page by page: time, size, text
  in order and on the right page, lost and invented words, headings, table rows, figures.
  `--compare before.json after.json` shows what a change did and whether it stays within
  the limits (accuracy never worse, time at most +10 %, size at most +5 %). How to use it and
  what each number means: [`tests/bench/README.md`](../tests/bench/README.md).
* **Real scientific articles** (`tests/bench/articles.list`). 165 articles of PubMed Central, taken at random, whose text is
  known from the XML of their publisher. `run_bench.py --fetch --set articles,articles-test` scores the headings, the
  paragraphs and the table cells in half a minute. This is the hardest test and the one closest to real use: in the 65
  articles that are only measured, 87 % of the headings are found, 81 % of the paragraphs stand in one piece, 93 % of
  the table cells are in the right row, 80 % of the tables are at least 90 % right, and 98 % of the Greek letters and
  signs are in the file (`tests/bench/README.md`).
* **Pages with a known reading order** (`tests/bench/make_layouts.py`). 34 small PDFs (36 pages) whose paragraphs are known in the
  order a person reads them: two and three columns, a paragraph that runs over from one column to the next, a full-width
  title and figure, a framed and a shaded box and a pull quote in the middle of a sentence, a caption beside its figure,
  footnotes, notes in the margin, a table and a listing between columns, a newsletter and a two-page paper - each also with
  the text stored line by line, bottom to top, in no order, or the box stored last. `run_bench.py --set layouts` scores the
  words in reading order and the paragraphs found whole, split or joined (`tests/bench/README.md`). The zoo has a Word
  report in two columns (`word-2col`, LibreOffice) whose stored order is right: it must come out unchanged.
* **Tables with known cells** (`tests/bench/make_tables.py`). 29 small PDFs whose tables have known cells: ruled
  grids, rules only above and below the header, no rules at all, cells over columns and rows, a header of two
  levels, cells that wrap, values stacked in a cell, names and amounts broken inside themselves, empty cells,
  tables over three pages (with the header printed again or not), register maps, ledgers, datasheet tables,
  monospace tables, and a chart with grid lines that is no table. `run_bench.py --set tables` scores each
  cell, row and value in its right row and column (see `tests/bench/README.md`).
* **The tests were tested.** 99 times one rule of the converter was broken
  on purpose. Every time at least one test failed.
* **Compiler checks.** No warning with `-Wall -Wextra -Wpedantic -Wshadow
  -Wconversion -Wsign-conversion` and more. All tests and all documents
  below also ran under AddressSanitizer and UndefinedBehaviorSanitizer
  without a finding.
* **Three real manuals:**

  | Document | Pages | Sections | Bookmarks found in the text | Time |
  |---|---|---|---|---|
  | RISC-V Debug Specification | 119 | 164 | 164 of 164 | 0.3 s |
  | Arm AAPCS64 (procedure call standard) | 65 | 125 | 124 of 124 | 0.2 s |
  | RISC-V Instruction Set Manual | 906 | 1015 | 218 of 218 | 2.6 s |

  In the third one the bookmarks only go down to sections like `2.1`. The
  converter found 797 more numbered headings in the text (`2.1.1` and
  deeper), so the largest section file is 35 kB instead of 210 kB. In each of the three manuals,
  half of the section files are smaller than 3 kB. `document.md`, the file
  a reader opens first, is 31 kB for the 906 pages.
  Every bundle was checked by a separate script: valid YAML, no broken
  link, every connection points to an existing node.
* **301 odd and damaged PDFs** from PDFium's own test collection, in two
  modes each: no crash, no hang. 273 were converted, 28 were refused with a
  clear message (damaged, password needed, no pages).
