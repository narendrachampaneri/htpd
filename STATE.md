# Where the work stands

Written on 2026-12-23, 16:25 UTC. Every number here was measured. The commits of the branches and the log of
`docs/ROADMAP.md` say more.

## In short

| Step | State | Branch |
|---|---|---|
| 1. Headings, speed, an unreadable file, hidden text | done | `claude/step-1-headings-speed` |
| 2. Real articles as a permanent test; lost spaces | done | `claude/step-2-real-articles-test` |
| 3. Signs with a wrong code are read from their shape | done | `claude/step-3-wrong-symbols` |
| 4. Tables | done | `claude/step-4-tables` |
| 4. The reader wins back its lost points, better questions | done | `claude/step-4-reader` |
| **Everything together, with the final numbers** | done | `claude/intelligent-euler-v8ycip` |

`main` (f2f3fd7) was not touched, and there is no pull request. The owner decides what goes to `main`. Take the last
branch: only there the reader was trained on the files with the new tables, and only there are the final documents.

## The numbers

The 65 articles that are only measured (all stages: `tests/bench/README.md` on the last branch):

| | `main` | now |
|---|---:|---:|
| Headings found | 77.9 % | 86.7 % |
| False headings | 163 | 135 |
| Paragraphs whole | 67.6 % | 74.8 % |
| Cells in their row | 85.5 % | 93.0 % |
| Tables with 90 % of their cells | 59.7 % | 79.2 % |
| Signs found (±, μ, ≤, Greek letters ...) | 83.1 % | 98.0 % |

The cells are counted more fairly since 2026-12-23 (a lost row does not take the row of another), so older notes have
smaller numbers for both sides.

HTPD and another free program (PyMuPDF4LLM 2.3) on the same 36 articles, one count for both (`scripts/score_pmc2.py`):

| | HTPD, `main` | HTPD, now | PyMuPDF4LLM |
|---|---:|---:|---:|
| Headings found | 84.4 % | 87.2 % | 78.0 % |
| False headings | 16.1 % | 15.2 % | 18.9 % |
| Paragraphs whole | 75.7 % | 77.8 % | 79.0 % |
| Cells in their row | 74.0 % | 84.2 % | 83.9 % |
| Tables with 90 % of their cells | 42.3 % | 57.7 % | 56.4 % |
| Tables not found at all | 7.7 % | 7.7 % | 2.6 % |

The fair part of it: only the 22 of these articles that are only counted and that nobody looked into (40 tables, so
one table is 2.5 %):

| | HTPD, `main` | HTPD, now | PyMuPDF4LLM |
|---|---:|---:|---:|
| Headings found | 93.5 % | 93.5 % | 83.7 % |
| False headings | 16.1 % | 16.1 % | 21.1 % |
| Paragraphs whole | 78.5 % | 79.2 % | 81.8 % |
| Cells in their row | 67.5 % | 78.8 % | 80.0 % |
| Tables with 90 % of their cells | 37.5 % | 57.5 % | 50.0 % |
| Tables not found at all | 7.5 % | 7.5 % | 5.0 % |

Reader, 111 test questions with an answer: right section first 0.721 -> 0.784, among the first five 0.928 -> 0.955, right
page 0.640 -> 0.685, answer in the text 0.856 -> 0.919. Chance alone moves the first number by about 0.08.

Time: the public bench as before (-0.2 %). A short article takes 0.09 s of the processor, it was 0.08 s. The slowest
article took 63 s and takes 8 s.

Checks of the last state: 237 tests of the converter, 190 of the reader, its evaluation and the training, 84 of the
bench, all in a fresh copy from GitHub, built with both build systems without a warning; the memory checker on all tests, 54
real PDFs and 1,370 damaged ones; 546 PDFs converted, 427 of them scored.

## Test with Claude itself

The prompt for new sessions is `scripts/claude-test-prompt.txt`, the first results are in `results/claude-pdf-or-htpd.md`: HTPD
costs fewer tokens for exact questions about a long manual, and more when a short document is read completely.

## Questions for the owner

1. **An old test expects the wrong page size.** `reader_gives_the_size_of_a_rotated_page_as_shown` wants 792 x 612 for page 2
   of `lowlevel.pdf`. Two other programs show this page as 612 x 792. `read_page` swaps the two numbers once too often.
   With the fix exactly this one test fails, and AGENTS.md (rule 2) says: ask before a test is changed. 8 of the 546 PDFs
   have turned pages. The change is ready: `patches/page-size.patch`. *May the test be corrected together with the code?*
2. **A question of the evaluation expects an old way of writing.** `debug-052` wants `Essential | GND | ...`. The file has
   `Essential [=====] | GND | ...`. *May the expected answer be brought up to date?*
3. **Words broken at the end of a line** ("re- ported"). The 100 articles have about 3,980 of them. Today they stay as they
   are. Rule that was tried: join the word only when the same word stands whole somewhere else in the same document. It
   finds 3,030 cases: 2,991 right, 0 wrong, 38 where the article uses both forms, 1 unknown. It changes what the
   documents promise today. *Should HTPD do it?*

## Known faults, for later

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
