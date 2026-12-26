# The HTPD benchmark

`run_bench.py` measures the converter on real PDFs: how fast it is, how big
the `.htpd` file is, and how much of the PDF's text, headings, table rows and
figures the file holds - page by page. Every change to the converter is
judged with it: run it before the change, run it after, compare.

It changes nothing in the converter. It needs `build/htpd`
(`make`), Python 3.10+ and `pdftotext` (poppler-utils, the reference for the
text of a page). No other library: the bookmarks of a PDF are read by a small
reader in the script itself.

## Quick start

```sh
make
python3 tests/bench/run_bench.py --tag before          # all documents that are available
# ... change the converter, make ...
python3 tests/bench/run_bench.py --tag after
python3 tests/bench/run_bench.py --compare build/bench/before.json build/bench/after.json
```

Each run writes `build/bench/<tag>.json` (all numbers), `<tag>.md` (the same
as tables) and `<tag>.details.json` (per document: the worst pages with the
text that is missing and extra, missing headings, missing figure captions).
`build/` is not committed.

`--compare` prints, for every document, each number that changed (time only
above the noise: 10 % and 0.05 s), the totals, and the limits of the work
rules:

| Limit | Rule |
|---|---|
| accuracy | no number of the "better is higher/lower" kind is worse, for any document |
| time | total conversion time at most 10 % above before |
| size | total `.htpd` size at most 5 % above before (unless the new data is the point of the change: then say how much and why) |

The exit code is 1 when a limit is broken, so a script can stop on it. A
number marked `WORSE` is not always a defect (a change that finds more
headings can add "extra" ones), but each one needs an explanation.

## The documents

| Set | Where | In git? |
|---|---|---|
| `private` | `private/bench/*.pdf` - your own PDFs | never: `private/` is git-ignored; nothing from it is committed, uploaded or put into a prompt |
| `eval` | `eval/docs/*.pdf` - the five public manuals of the evaluation (`eval/get_docs.sh`) | no (downloaded, checked by SHA-256) |
| `zoo` | `build/zoo/*.pdf` - the document zoo (`tests/zoo/make_zoo.py`; only the makers installed on the machine). Its Word, slides and `word-*` PDFs are tagged PDFs: `word-tagged` has no bookmarks, `word-flat` also sets its headings like body text, `word-hf` has a running header and a page number | no (made) |
| `data` | `tests/data/*.pdf` - the small test PDFs (`tagged*.pdf` are tagged by hand; `reading_order.pdf` has a `reading_order.truth.json` and is scored like the `layouts`) | yes |
| `tables` | `build/tables/*.pdf` - tables whose cells are known (`tests/bench/make_tables.py`; needs reportlab). Each PDF has a `<case>.truth.json` next to it; the bench scores the table cell by cell (see "Tables with known cells") | no (made) |
| `layouts` | `build/layouts/*.pdf` - pages whose reading order is known (`tests/bench/make_layouts.py`; needs reportlab): columns, a full-width title and figure, side boxes, pull quotes, captions, footnotes, margin notes, a newsletter and a paper - each also with the text stored in another order. Each PDF has a `<case>.truth.json`; the bench scores the words in reading order and the paragraphs (see "Reading order with known paragraphs") | no (made) |
| `articles` | `build/articles/dev/*.pdf` - 100 scientific articles, each with the text of its publisher next to it as XML (see "Articles with the text of their publisher"). Learn from these | no (downloaded, checked by SHA-256) |
| `articles-test` | `build/articles/test/*.pdf` - 65 more. Only measure them: whoever looks into one to fix something has no honest number any more | no (downloaded, checked by SHA-256) |

`tests/bench/make_long_tagged.py <folder>` writes two tagged PDFs of 320 pages without bookmarks (headings set
like body text, and headings set bold and larger) to measure what the tag gate of `--tags auto` costs and gives:
`run_bench.py <folder>` (see "Tagged PDFs" in [`docs/INTERNALS.md`](../../docs/INTERNALS.md#tagged-pdfs)).

The default (`--set auto`) takes `private` when it holds PDFs, then every
public set that is present. `--set public` takes only `data,eval,zoo,tables,layouts,articles`;
`--set eval,zoo` any list; a folder as argument takes that folder.
`--fetch` downloads the eval PDFs and the articles (about 200 MB) and makes the zoo when they are missing.
`--only REGEX` runs the documents whose `set/name` matches.

`tests/bench/baseline-public.json` and `.md` are the numbers of the public set
at the time the bench was made (eval and `data`; the zoo of that machine: Word,
slides and Chromium-printed web pages). The accuracy numbers do not depend
on the machine; the times do. Always run a fresh "before" on your own machine.

## What is measured

All numbers are per document and for all documents together.

**Speed and size.** `time s` is the wall time of `htpd convert --single`,
the fastest of `--repeat` runs (default 3); `cpu s` the CPU time of that run.
`size B` is the size of the `.htpd` file; `figures B` the part of it from the
line `# Figures` to the end (the base64 pictures).
The conversions run one after the other so they do not disturb each
other; the comparison with the PDFs runs in parallel (`--jobs`).

**Text.** For each page the words of `pdftotext -layout` are compared with
the words under every `<!-- page N -->` of the file (all sections that hold
that page, in file order). A word is letters and digits; punctuation does not
count (so `inter-` + `rupt` equals `inter-rupt`), and symbols like `°` `±`
`→` do.

| Number | Meaning | Better |
|---|---|---|
| `words in order` | share of the PDF's words found on their page in the same order (longest common subsequence) | higher |
| `words on page` | share found on their page, in any order | higher |
| `pages ok` of `pages with text` | pages with at least 99 % of their words in order and at most 5 % extra words | higher |
| `lost words` | words of the PDF that are on no page of the file | lower |
| `moved words` | words missing on their page that stand on another page (a wrong page mark) | lower |
| `invented words` | words of the file that are in no page of the PDF | lower |
| `missing pieces`, `extra pieces` | runs of consecutive missing / extra words (a cell, a line); the details file shows examples | lower |
| `headers kept` | running headers/footers that the converter listed as removed but that are still in the text of a page | lower |

Running headers and footers that the converter lists under "Removed ... running header/footer lines" in
its conversion notes are expected to be missing: they are taken out of the PDF's page before the
comparison. Where it names only one example of a header that changes (a chapter title with the page),
the lines in the same place on at least three pages that share two words with the example count too.
A one- or two-word pattern (a page number) must be a whole line. Headings of the file that are not in
the text of their page (a running title, "Page 3-4") are labels, not text: they are not counted as
invented words.

**Headings.** The bookmarks of the PDF, or - when it has none - a table of contents printed in its first pages
(lines that end in a page number after dots or wide space; at least five), against `# Contents` of the file.
Titles are compared without their number and without punctuation.

| Number | Meaning | Better |
|---|---|---|
| `headings found` of `headings in PDF` | titles of the PDF that are in `# Contents` | higher |
| `headings missing` | the rest | lower |
| `headings extra` | titles in `# Contents` that are not in the PDF's list (numbered headings found in the text, "Front matter", parts cut by pages) | no verdict |

A document with neither bookmarks nor a printed contents has `-` here.

**Tables.** The PDF side: lines of `pdftotext -layout` with three or more cells (gaps of two spaces or more)
that have another such line within two lines - a table, not a heading set in three pieces.
The file side: lines with ` | ` in a `text` block.

| Number | Meaning | Better |
|---|---|---|
| `rows found` of `rows in PDF` | PDF rows whose words (in order) are inside one row of the file on the same page; a row with a joined wrapped cell still counts | higher |
| `rows in file` | lines with ` | ` | no verdict |
| `stray rows` | rows of the file with three or more cells that hold text and no PDF row (a row with empty cells is counted by its cells with text) | lower |

**Figures.** The PDF side: lines that start with `Figure N.`, `Figure N:`, `Fig. N -` or are only `Figure N`
(not a line of a list of figures that ends in a page number); each (page, label) once.
The file side: the `![F` image lines.

| Number | Meaning | Better |
|---|---|---|
| `figures found` of `captions in PDF` | captions with an image line of the same label on the same page | higher |
| `figures in file` | `![F` lines (pictures without a caption count) | no verdict |
| `duplicate figures` | a second image line for the same caption on a page | lower |
| `figures no image` | an image line `#F<n>` with no picture in `# Figures` | lower |
| `notes = figures` | 1 when the number of figures in `# Conversion notes` equals the number of `![F` lines | higher |

**Tables with known cells.** For the PDFs of `make_tables.py` the truth is the list of rows and cells as a
person reads them (a cell of several lines is one cell; a name broken inside itself - `LCD_P2` over `4` - is one
name; a cell over columns or rows is its text, a space and `[>]`, `[>>]` or `[=]`, the cells it covers are
empty). A row of the truth is matched to the row of the file with most of its cell texts; a row of the file is
used once. A row-level page mark inside a table block (`<!-- page N -->`, FORMAT.md 4.2) moves the page of the
rows after it.

| Number | Meaning | Better |
|---|---|---|
| `cells exact` of `cells in truth` | every cell, empty ones too, equal to the cell in the same column of the matched row (a span mark counts) | higher |
| `rows exact` of `rows in truth` | rows whose cells are all exactly right | higher |
| `values right place` | cells with text in the right row and the right column (span marks ignored) | higher |
| `values right row` | cells with text found as a cell of the right row, in any column | higher |
| `rows right page` | rows on the page where the PDF prints them | higher |
| `extra rows` | rows of the file (two cells or more) that match no row of the truth: a cell cut into rows, the lines of a chart taken for a table | lower |

**Reading order with known paragraphs.** For the PDFs of `make_layouts.py` the truth is the list of paragraphs
of every page in the order a person reads them (columns left to right, a full-width title or figure ends the
columns above it, a side box, a pull quote and a margin note after the paragraph they stand in or beside, a
caption right after its figure, footnotes at the end of the page). The file's text is cut into blocks (a
paragraph, a block of rows or code, a heading; a picture line or a blank line ends a block) and its words of
each page are compared with the truth of that page. A heading made up for a document that has none
("Page 3", "Front matter") is not counted. For these documents the numbers of `pdftotext` that depend on the order of
the words (words in order, pages ok, missing and extra pieces, table rows) are not given (`-`): `pdftotext -layout`
reads across columns, so they would count a right reading order as a loss. Lost, moved and invented words are given.

| Number | Meaning | Better |
|---|---|---|
| `layout words in order` of `layout words in truth` | words of the truth found on their page in the same order (longest common subsequence) | higher |
| `layout extra words` | words of the file on a page that are not part of that match (out of order, or not in the truth) | lower |
| `layout pages ok` of `layout pages` | pages whose words are all in order with no extra word | higher |
| `paragraphs whole` of `paragraphs in truth` | paragraphs of the truth found complete in one block of the file | higher |
| `paragraphs split` | paragraphs whose words stand in two runs or more (in two blocks, or cut by other text) | lower |
| `blocks joined` | blocks of the file that hold words of two paragraphs or more | lower |

**Articles with the text of their publisher.** PubMed Central has every article twice: as the PDF of the publisher
and as XML in which each heading, paragraph and table cell of the same text is marked. `articles.py` reads the truth
from the XML. The articles of `articles.list` are a random sample of those with a free licence (CC0 or CC-BY) and a PDF
of at most 3 MB; nobody picked them by hand. They are converted once, without pictures and OCR, because they are
there for the text: both parts together take about half a minute.

| Number | Meaning | Better |
|---|---|---|
| `article headings` of the headings in the truth | titles of the text that are a heading of the file (their numbers, spaces and hyphens do not matter) | higher |
| `false headings` | headings of the file that are no title of the article | lower |
| `article paragraphs` of the paragraphs in the truth | paragraphs of twelve words or more that stand whole in one block of the file (at least 85 % of their runs of four words). A page break or a figure between two parts of a paragraph cuts it | higher |
| `article cells` of the cells in the truth | table cells with text that are found in the right row | higher |
| `article tables` of the tables in the truth | tables with at least 90 % of their cells found | higher |
| `article signs` of the signs in the truth | Greek letters and signs of mathematics and units (`±`, `×`, `°`, `≤`, `μ` ...) that are in the file. A PDF may store them under a wrong code, or under none. Only their number counts, not their place | higher |
| `extra signs` | signs that the file has more often than the article: a wrong one, or one in a figure, whose text the XML does not hold | lower |

`<tag>.details.json` lists the missing and the false headings, the paragraphs that were cut and the missing signs (not
for `articles-test`). As for the `layouts`, the numbers that depend on the order of `pdftotext` are not given. `pdftotext`
also reports text that nobody can see on the page (FORMAT.md 7, "Hidden text"): it counts as lost here. And it gives
every sign with the code of the PDF: where the converter reads `±` from its shape and the PDF says `6`, one word counts
as lost and one as invented.

```sh
python3 tests/bench/run_bench.py --fetch --set articles,articles-test --tag articles
```

2026-12-23 to 25, the converter before the work of these days (commit f2f3fd7) and after each part of it. `articles` are
there to learn from, `articles-test` are only measured:

| `articles` (100) | headings found | false headings | paragraphs whole | cells in their row | tables 90 % right | signs found |
|---|---:|---:|---:|---:|---:|---:|
| before | 83.6 % | 216 | 72.6 % | 81.3 % | 64.0 % | 83.9 % |
| headings, hidden text, lost spaces | 87.3 % | 195 | 75.0 % | 81.3 % | 64.0 % | 83.9 % |
| signs read from their shape | 87.3 % | 195 | 76.3 % | 81.9 % | 66.5 % | 98.4 % |
| tables stored cell by cell | 87.3 % | 195 | 76.3 % | 94.4 % | 84.9 % | 98.4 % |
| words broken at line ends | 87.3 % | 195 | 79.9 % | 94.6 % | 85.4 % | 98.4 % |
| captions are no headings, a paragraph around a figure is read to its end | 87.3 % | 109 | 80.5 % | 94.6 % | 85.4 % | 98.4 % |
| headings that the bookmarks leave out, none inside a sentence | 91.2 % | 102 | 80.5 % | 94.6 % | 85.4 % | 98.4 % |

| `articles-test` (65) | headings found | false headings | paragraphs whole | cells in their row | tables 90 % right | signs found |
|---|---:|---:|---:|---:|---:|---:|
| before | 77.9 % | 163 | 67.6 % | 85.5 % | 59.7 % | 83.1 % |
| headings, hidden text, lost spaces | 86.7 % | 135 | 73.9 % | 85.5 % | 59.7 % | 83.1 % |
| signs read from their shape | 86.7 % | 135 | 74.8 % | 87.8 % | 64.8 % | 98.0 % |
| tables stored cell by cell | 86.7 % | 135 | 74.8 % | 93.0 % | 79.2 % | 98.0 % |
| words broken at line ends | 86.7 % | 135 | 80.5 % | 93.0 % | 79.9 % | 98.0 % |
| captions are no headings, a paragraph around a figure is read to its end | 86.7 % | 85 | 81.1 % | 93.0 % | 79.9 % | 98.0 % |
| headings that the bookmarks leave out, none inside a sentence | 87.1 % | 91 | 81.0 % | 93.0 % | 79.9 % | 98.0 % |

## The Markdown form

```sh
python3 tests/bench/check_markdown.py                               # data, eval and articles
python3 tests/bench/check_markdown.py --set articles-test --no-text # only numbers
python3 tests/bench/check_markdown.py my.pdf --args '--ocr off'
```

converts every PDF with `--single` and with `--md` and compares the two files: every word and every sign of the text, on the same
page and in the same order, and every heading with its level and page. What the Markdown form leaves out (FORMAT.md section 12)
is checked, too: an entry of a printed list of contents may only be missing when the file has its title as a heading or
a caption. Anything else is an error, and the exit code is 1. It also prints the words and signs and the characters of the `.md` files as
a share of those of `pdftotext`, and the time of both conversions.

## How far to trust the numbers

The reference is `pdftotext`, not the truth. Be aware of what it gets wrong, so you do not chase it:

* **Reading order.** `pdftotext -layout` reads across columns and tables by line. HTPD keeps the order
  the PDF stores (FORMAT.md 4.2). On two-column pages and in tables, words are "in order" for one and not for
  the other, so `words in order` is below `words on page`. This difference is the same before and after; compare.
* **Wrapped names.** A long name broken over two lines (`_TLSGD_ADR_` / `PREL21`) is two words for
  `pdftotext` and one for the converter. Where a word of the file is missing from the PDF's page but is two
  words of the PDF that the file lacks, put together, the bench counts the name as found (`names joined`).
  A PDF word that is the first five letters or more of a longer word of the file also matches in the rows
  (pdftotext cuts a name where the file has it whole). The bench cannot tell a right join from a wrong
  one - the cells of `make_tables.py` can.
* **Words broken at the end of a line** ("us-" / "age") that the converter writes whole ("usage") count as joined
  names, too. In a row the first part is only found when it has five letters or more, so such rows count as missing:
  30 rows of the public set since this rule. And where the same word also stands in a header that was taken out, the
  whole word is counted for that one and the two parts as lost words.
* **Rotated text, scans, other scripts.** `pdftotext` drops or garbles sideways pages and some Indic
  scripts. A PDF without a text layer (a scan) has no reference: its text, table and figure numbers are `-`
  (it still counts for time, size and headings from bookmarks).
* **Table rows and captions** are found by rules on the layout text; they miss tables set with single spaces and
  count lines of a layout that only look like rows. The numbers are good for before/after, not as absolute
  measures of the converter. The converter's own measure with a known truth is `tests/zoo/run_zoo.py`.
* **Time.** The converter uses all cores. Run on a quiet machine; the single documents under 1 s move by 10 % or
  more between runs. Use `--repeat 5` to decide a close case, and look at the totals, not at one small document.

## Your PDFs

Put them into `private/bench/` (git-ignored). Names and contents never leave the machine; do not paste
a report of them into a commit message or an issue. The reports stay in `build/bench/`.
If `private/bench/` is empty the tool still runs on the public sets.

## Other options

```
--converter PATH         another build (for example one built with -fsanitize=address,undefined: a crash or
                         a finding makes that document fail and the run exit with 1)
--converter-args '...'   extra options for `htpd convert`, for example '--ocr off', '--headings text' or '--tags on'
                         (the structure tags of a tagged PDF are read by default only when the headings found without
                         them are poor)
--repeat N               conversions per document, the fastest counts (default 3)
--jobs N                 parallel comparisons (default 4); the conversions are always sequential
--tag NAME --out DIR     names of the report files (default `bench`) and their folder (`build/bench`)
--compare A.json B.json  compare two reports (`--md FILE` also saves the comparison)
```

## Test of the tool

```sh
python3 -m unittest discover -s tests/bench -p 'test_bench.py'
```

Tests the words, the alignment, the removal of headers, the reading of a `.htpd` file and of PDF bookmarks, the
rules for rows and captions, the comparison and the limits - and, with `build/htpd` and `pdftotext` present, one
conversion of `tests/data/sample.pdf` end to end.
