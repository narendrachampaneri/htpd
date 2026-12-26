# Roadmap

What HTPD wants to be, and what comes next. What is already done stands in the
[changelog](../CHANGELOG.md).

## The goal

**The best way to give a PDF to an AI, whatever the AI is:** the exact text with its pages,
in as few tokens as possible, on your own computer. An AI that reads what HTPD gives it must
get the same facts, values and pages as a careful person who reads the PDF.

Correct text, pages, structure, tables and figures come first. Speed and size come second,
and never at the price of the first.

## Next

**Everywhere, in one step**

- Ready programs for Windows and macOS. Today the ready program is for Linux (Windows with WSL).
- One package that brings the program and its search network: `pip install`, and it works.

**Text accuracy**

- A small heading that stands inside the first line of its paragraph ("*2.1. Subjects.* The study was ...") starts a
  section. Today it stays text. It is the largest group of headings that HTPD still misses in scientific articles.
- A line of text that starts with a number ("3.5 years after ...") is never taken for a heading.
- A column edge that was worked out from gaps never cuts a word (`Sym | bol`).
- One stored line that holds two columns in different sizes: each part keeps its own size.
- Header rows of tables without lines, also when a header has two lines.
- A table that goes on from the bottom of one column to the top of the next is one table.
- A box that touches the text around it is read after the paragraph it interrupts.
- Lines that only a printed page needs are left out: "(continues on next page)", a header that holds only the name of
  the chapter, page numbers that stand loose between the paragraphs.
- A ligature with a wrong code (`Th` that the PDF stores as `(`) is read from its shape, as single signs are.

**Links and terms**

- Printed references without a link in the PDF ("see Section 4.2", "Table 2-3") lead to their
  place, but only where the target is certain. A wrong target is worse than none.
- A table is found by the name in its caption.
- A short list of the terms a document defines ("Memory Protection Unit (MPU)").

**Search**

- Questions in other languages than English.
- Questions whose answer stands in several places of the document.

**Speed and size**

- The largest costs of the conversion removed, with the same file as result.
- Figures packed smaller without loss.

## Not planned, and why

- **A large layout model** (tens to hundreds of megabytes, a graphics card). HTPD stays light.
  The rules for tables and reading order cover digital PDFs. We look at it again if scans need it.
- **Tesseract inside the program.** It would only make scanned pages faster and would make the
  build heavier. HTPD runs the Tesseract program when it is installed.
- **Word, HTML and other formats as input.** PDF comes first.
- **A summary of the document.** HTPD hands on exact text. Summaries are the work of the AI.
