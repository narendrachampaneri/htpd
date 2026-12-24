# Claude with the PDF and Claude with the HTPD file

2026-12-23 and 24, Claude Code 2.1.357, Claude Opus 5.6, effort medium. Every run was a new session in an empty folder with
the prompt of `scripts/claude-test-prompt.txt`. The numbers come from the log of each session (`scripts/measure.py`).
One run each, so small differences can be chance.

| | PDF | HTPD file |
|---|---:|---:|
| **Article, 14 pages (PMC10651403.1), four general questions: the whole document is read** | | |
| Tokens for opening the document | 17,170 | 27,421 |
| Time | 53 s (a little too high) | 43 s |
| Price at API rates | $0.42 (a little too high) | $0.46 |
| Cells of the largest table that are right | 130 of 130 | 129 of 130 |
| **Manual, 172 pages (riscv-priv), five exact questions of the practice set** | | |
| Tokens for opening the document | 27,638 | 15,948 |
| Time | 25 s | 32 s |
| Price at API rates | $0.44 | $0.37 |
| Right answers | 5 of 5 | 5 of 5 |

* Claude Code shows a PDF page to Claude as one picture, about 1,200 tokens. The HTPD file gives the text of the page, about
  1,950 tokens for a page of the article. So the HTPD file costs more when everything is read, and less when Claude can
  search and open only the parts it needs. In a PDF it cannot search.
* The question whose answer is not in the manual: with the HTPD file Claude was sure (it searched the whole text), with
  the PDF only partly (it had not seen all pages).
* In a first try with `sample.pdf` Claude named "inter-rupt" as a fault of the HTPD file: a word broken at the end of a line.
