# Where the work stands

Written on 2026-12-26. Every number here was measured. The commits of the branches say more.

## In short

**Everything is done and stands on `main`.** The owner agreed on 2026-12-26: pull request 1 is merged (all the work of the
steps below), and pull request 2 brings version 0.2.0.

| Step | Branch |
|---|---|
| 1. Headings, speed, an unreadable file, hidden text | `claude/step-1-headings-speed` |
| 2. Real articles as a permanent test; lost spaces | `claude/step-2-real-articles-test` |
| 3. Signs with a wrong code are read from their shape | `claude/step-3-wrong-symbols` |
| 4. Tables; the reader wins back its lost points, better questions | `claude/step-4-tables`, `claude/step-4-reader` |
| 5. Three fixes: broken words, size of turned pages, one question | `claude/step-5-three-fixes` |
| 6. A small Markdown file for any AI (`convert --md`) | `claude/step-6-markdown` |
| 7. `htpd ask` and `htpd mcp`: a PDF and a question in, the right lines out; the search network | `claude/step-7-ask` |
| 8. The comparison with six other free tools | `claude/step-8-score-table` |
| 9. The final network, a new front page, headings that the bookmarks leave out | `claude/step-9-clean` |

Each branch holds all branches before it.

## What comes next

1. The owner publishes release 0.2.0 (`front-page/release.md` is the text of its page). GitHub then builds the packages,
   puts them on the page, and brings the reader to PyPI and into the MCP registry.
2. The owner can delete the old branches: `main` holds all their work. Not this one. From the workspace of the AI it is
   not possible, and neither is a change of the settings of the GitHub page (description, topics, private reports).
3. `docs/ROADMAP.md` has the open points. The largest one for the text: small headings inside the first line of a
   paragraph.

The numbers of now stand in `README.md`, `docs/BENCHMARK.md`, `tests/bench/README.md` and `model/search/README.md` of
`main`. **All that follows is the state of 2026-12-24.**

## The numbers

The 65 articles that are only measured (all stages: `tests/bench/README.md` on the last branch):

| | `main` | now |
|---|---:|---:|
| Headings found | 77.9 % | 86.7 % |
| False headings | 163 | 135 |
| Paragraphs whole | 67.6 % | 80.5 % |
| Cells in their row | 85.5 % | 93.0 % |
| Tables with 90 % of their cells | 59.7 % | 79.9 % |
| Signs found (±, μ, ≤, Greek letters ...) | 83.1 % | 98.0 % |

The cells are counted more fairly since 2026-12-23 (a lost row does not take the row of another), so older notes have
smaller numbers for both sides.

HTPD and another free program (PyMuPDF4LLM 2.3) on the same 36 articles, one count for both (`scripts/score_pmc2.py`):

| | HTPD, `main` | HTPD, now | PyMuPDF4LLM |
|---|---:|---:|---:|
| Headings found | 84.4 % | 87.2 % | 78.0 % |
| False headings | 16.1 % | 15.2 % | 18.9 % |
| Paragraphs whole | 75.7 % | 81.8 % | 79.0 % |
| Cells in their row | 74.0 % | 84.2 % | 83.9 % |
| Tables with 90 % of their cells | 42.3 % | 59.0 % | 56.4 % |
| Tables not found at all | 7.7 % | 7.7 % | 2.6 % |

The fair part of it: only the 22 of these articles that are only counted and that nobody looked into (40 tables, so
one table is 2.5 %):

| | HTPD, `main` | HTPD, now | PyMuPDF4LLM |
|---|---:|---:|---:|
| Headings found | 93.5 % | 93.5 % | 83.7 % |
| False headings | 16.1 % | 16.1 % | 21.1 % |
| Paragraphs whole | 78.5 % | 84.1 % | 81.8 % |
| Cells in their row | 67.5 % | 78.9 % | 80.0 % |
| Tables with 90 % of their cells | 37.5 % | 60.0 % | 50.0 % |
| Tables not found at all | 7.5 % | 7.5 % | 5.0 % |

Reader, 111 test questions with an answer: right section first 0.721 -> 0.784, among the first five 0.928 -> 0.955, right
page 0.640 -> 0.685, answer in the text 0.856 -> 0.928 (0.009 of it by the corrected question). Chance alone moves the first number by about 0.08.

Time: the public bench as before (-0.2 %). A short article takes 0.09 s of the processor, it was 0.08 s. The slowest
article took 63 s and takes 8 s.

Checks of the last state (2026-12-24): 245 tests of the converter in both builds, 190 of the reader, its evaluation and
the training, 84 of the bench, no warning, 27 difficult PDFs without a crash, the memory checker on all tests and 97 PDFs without
a report. The day before, on the state without the three fixes: the memory checker on 54 real PDFs and 1,370 damaged ones; 546 PDFs converted, 427 of them scored.

## Test with Claude itself

The prompt for new sessions is `scripts/claude-test-prompt.txt`, the first results are in `results/claude-pdf-or-htpd.md`: HTPD
costs fewer tokens for exact questions about a long manual, and more when a short document is read completely.

The full test, with and without HTPD, is in `with-without/` (2026-12-24): a strong model is right on every question both
ways, and HTPD is not faster. Only the search pays off: a question costs 13 times less when Claude gets the picked parts
and not the text of the whole PDF. The whole `.htpd` file in a chat costs 4.8 times more than the text of the PDF.

## Questions for the owner

* The owner's own PDF is needed as a file for the second half of the test (`with-without/README.md`).
* Which of the four proposed changes there shall be made?

The owner agreed to three points on 2026-12-24, and all are done (`claude/step-5-three-fixes`):

1. **Size of turned pages.** The old test expects 612 x 792 now, and `read_page` no longer swaps the two numbers. A figure at
   the right side of a page that is stored turned was cut before (`scripts/turned_figure.py` makes such a page).
2. **The question `debug-052`** expects the row as the file writes it.
3. **Words broken at the end of a line** are whole when the document shows them whole in another place. In the 100 articles
   78 % of them are whole now. `scripts/joined_words.py` holds every changed word against the publisher's text: 3,154 right,
   11 that the article writes in both ways, 2 that the publisher's text does not have, none clearly wrong.

## Known faults, for later

* About one in five broken words keeps its hyphen, because the document shows it nowhere whole. Without a dictionary
  nothing tells that it is one word. Words in tables that are read from the tags of the PDF are not joined either.
* A title with text behind it in the same line, and bold words at the start of a paragraph that are a title.
* Headings of the form `2.A | Patients`.
* One LaTeX article whose text layer holds only wrong characters.
* Single `|` in lines of text in 6 articles.
* Footers that stand on a little less than 40 % of the pages stay in the text.
* Words of a logo that are set with wide gaps are cut into letters.
* Big signs of sums that are stored as letters, and the pieces of tall brackets in formulas, are not read.
* A single large first letter in a decorative font can be taken for a sign (16 of 2,752 made-up pages).
* Tables whose cells hold lists with bullets in several columns stay mixed up (PMC10203924.1).
* Two rows of two lines stored as one cell ("Z" over "P value") are one row when no block of three lines stands in the table.
* "Not found" is too strict for people's own words: 134 of the 374 written questions (the threshold was left alone).

## Tried and not used

* **A tiny model for headings.** Together with the rules F1 0.881 to 0.903 on 324 articles to learn from, 0.871 to 0.893 on
  102 others, where the gain is not certain (95 % range -0.000 to +0.046) (`results/headings-with-a-tiny-model.txt`).
* **Another network for the signs.** Four more trainings (`results/judge-a*.txt`) and longer lists of signs (`judge-b*.txt`)
  read fewer signs than the network in the program.
* **`--table-pages join`** for the reader: the same sections, one right page less on the tuning questions.
* **Votes over all letters of a font** to tell decorative fonts from sign fonts: it lost up to 600 right signs in 3 articles.

## Rules of this work

* A test comes first and fails without the change. All tests pass before a commit. One topic for each commit.
* Never tune on test documents: the 65 articles of `articles-test`, the test questions of the evaluation.
* No document, and nothing made from it, goes into the repository.
