# Changelog

All changes that a user notices. The newest version is on the
[release page](https://github.com/narendrachampaneri/htpd/releases). Before version 1.0
the file format may still change ([`docs/FORMAT.md`](docs/FORMAT.md), section 10).

## 0.2.0 - 2026-12-26

### Added

- **`htpd ask`**: a PDF and a question go in, the few passages that answer it come out, with their
  pages. A small neural network inside the program finds them, also when the question uses other
  words than the document. No Python, no graphics card, no internet ([`docs/ASK.md`](docs/ASK.md)).
- **`htpd mcp`**: the same for every AI program that speaks the Model Context Protocol.
- **`htpd convert --md`**: one lean Markdown file for any AI chat, with a mark at the start of every
  page. For manuals it needs fewer tokens than the plain text of the PDF
  ([`docs/FORMAT.md`](docs/FORMAT.md), section 12).
- **Signs with a wrong code** (a `±` that the PDF stores as `6`) are read from their shape by a small
  neural network that is part of the program. Every sign it corrects is listed in the notes of the file.
- **Tagged PDFs**: headings, lists and tables from the structure that the PDF itself holds (`--tags`).
- **Tables drawn with lines** are read cell by cell, with cells over several columns or rows. A table
  over several pages can be written as one (`--table-pages join`).
- **Reading order** of pages with columns, boxes, pull quotes and notes in the margin (`--order`). A
  paragraph that a table or a figure at the end of a page cuts in two is read to its end first.
- **Benchmarks** with known answers: 165 scientific articles, tables, page layouts.

### Changed

- The Claude Code plugin answers a question about a PDF in one step, without converting it first.
- Headings are found in many more documents: `1 | Introduction`, headings that differ only in colour or
  weight, headings that the bookmarks of the PDF leave out. Entries of a list of references, web addresses, the
  captions of figures and words in italics that fill a line are no headings any more.
- Paragraphs that only a set-in first line tells apart (most journals, many books) are paragraphs of their own.
- Tables that the PDF stores cell by cell, and columns set close together, come out in the right rows.
- Words broken at the end of a line are written whole when the document shows them whole in another place.
- Page numbers and running headers are also found where the margins are wide (most LaTeX documents) and on turned
  pages. Before, they stayed in the text of nearly one document in five.
- The reader understands merged cells and tables over several pages. Its re-ranker was trained again.

### Fixed

- The head of a table that stands at the top of every page (a parts list) was taken for a header of the page and left out.
- Text that a cropped picture hides is left out. Before, some articles held an older page of themselves.
- The space behind a letter that leans over it is kept (`of study`, not `ofstudy`).
- A bookmark is found on its page also when its title is long or holds the codes of a web page (`&gamma;` for `γ`).
- A figure at the edge of a page that is stored turned is no longer cut.
- Pages with very many shapes: the slowest article takes 8 s instead of 63 s.
- Font names in the notes are always valid UTF-8, so the reader opens every file.

## 0.1.2 - 2026-10-23

### Added

- Claude Code plugin and the pip package `htpd-reader`, without dependencies.
- Headings from a table of contents that is printed in the document.
- A page that cannot be read, because no OCR is installed, is kept as a picture.

### Changed

- Tables set tight (LaTeX, web pages, slides) come out as rows, with their header.
- Scans: headings by size and weight, bullets kept as list items.
- Headers and footers are also removed in short documents and on the empty pages of books.

### Fixed

- Hindi and Gujarati: no letter twice, spaces between words found.

## 0.1.1 - 2026-10-21

First public version: the converter with figures and OCR, the reader with its re-ranker, the MCP server
and the skill for AI apps.
