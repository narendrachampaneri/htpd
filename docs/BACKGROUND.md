# Background: why HTPD is the way it is

The rules for coding agents are in `AGENTS.md`, the format in
`docs/FORMAT.md`, the converter in `docs/CONVERTER.md`, the reader in
`docs/READER.md`.

## The idea

An AI that reads a large document - a 300-page PDF, say - as one long text
loses details, uses many tokens and cannot say on which page something
stands. HTPD gives the AI the document in a form made for it:

* **The converter** turns a document into an HTPD file: the document's own
  sections, every paragraph, table and code block with its page, the
  tree of headings, the links between sections, its figures as pictures
  with their captions, and the text inside pictures read by OCR. It never
  summarises or rewrites.
* **The search** (`htpd ask`, `htpd mcp`) finds, for a question, the few
  passages that answer it and hands exactly that text, with its pages, to
  any AI. It takes the PDF as it is.
* **The reader** in Python does this for `.htpd` files, for people who want
  to use HTPD in their own code or cannot run the program. It answers from
  the file or says "Not found in this file." with the reason.

A single `.htpd` file also works with no tool at all: it starts with
reading rules that tell any AI how to use it.

## Decisions

* **No new format from scratch.** An HTPD bundle is a valid bundle of the
  Open Knowledge Format (OKF 0.2), plus HTPD's own fields under `htpd:`.
* **Exact text with pages.** Every piece keeps the original text and its
  page. Nothing is summarised, rewritten or guessed - not by the converter,
  not by OCR (unsure words are left out), not by the reader.
* **Local, free and light.** Everything runs on a normal PC, offline,
  without a graphics card and without any download of a model. The program
  is C++23 with PDFium; OCR uses the free Tesseract program when it is
  installed. The reader is plain Python. Large language models were
  considered and dropped: they are slow on a normal processor, and they
  write text of their own.
* **A small neural network inside the program.** The first search compared
  words. It was good at questions that use the words of the document and
  poor at those of people who have not read it: "how hot may it get" shares
  no word with "maximum junction temperature". So `htpd ask` has a network
  that reads the question together with the passage. It is a part of the
  program, about 28 MB, and it chooses text, it never writes any
  ([`model/search/README.md`](../model/search/README.md)).
* **No false "not found".** The older reader says "Not found in this file."
  when a word of the question is missing. For questions in people's own
  words that was wrong far too often. `htpd ask` always gives the closest
  passages, and whoever reads them sees whether they answer.
* **Measured, not promised.** Every number comes from a program in this
  repository: for the reader the evaluation harness (`eval/report.md`), for
  the search network its model card, for the text of the PDF the benchmark
  (`docs/BENCHMARK.md`). Test documents are never used for tuning or training.
* **Private documents stay private.** They are never committed, uploaded or
  put into a prompt for a cloud model.

## What real documents taught

* Header and footer removal at first deleted real text; it now needs a
  repeated position at the page edge.
* Bookmarks are often too coarse, so numbered headings found in the text
  are added below them; documents with few headings get parts where their
  running header changes and parts of about two pages.
* Code listings need their spacing, so monospace fonts are measured from
  their character widths. Empty table cells are only marked when the
  columns are certain. Raised numbers stay raised (`2³¹`, not `231`).
* A question in the user's words is the hard case, for the search and for
  "not found". Questions written by someone who has just read the page use
  its words, so a test made of them looks far too good. The tests now hold
  questions of both kinds.
