# Where the work stands

Written on 2026-12-23, 05:45 UTC. Newer things are in the commits of the branches and in the log of `docs/ROADMAP.md`.
Every number here was measured. Where a number comes from is in brackets.

## Stopped and saved on 2026-12-23, 06:06 UTC

The work was stopped here because a usage limit was near. Nothing is lost:

* Step 3 is on its branch up to cd807e5. New since the text below: tests for five rules, the rule on hidden text is gone
  (it changed nothing), 11 s became 0.2 s for a PDF without any codes, the better recipe of the training. Both last
  trainings are finished: `unfinished/signs/net-a2.cpp` (the same signs) and `net-b2.cpp` (more signs). **Next: judge
  both, choose one, run the last checks, write the documents** (`unfinished/signs/card.md` is a draft of the model card).
* Step 4, tables: a helper was in the middle of a new way to read tables from the stored order of their cells:
  `unfinished/tables/tables.patch`, for commit 0c04e59. Not tested to the end.
* Step 4, reader: new questions on nine free manuals are written (`unfinished/reader/raw`, `q`), no result yet.
* Second look at the code of step 3: `unfinished/review`. No report yet.

## In short

| Step | State | Branch |
|---|---|---|
| 1. Headings, speed, an unreadable file, hidden text | done | `claude/step-1-headings-speed` (a2ee5b6) |
| 2. Real articles as a permanent test; lost spaces | done | `claude/step-2-real-articles-test` (cfa2ff8) |
| 3. Signs with a wrong code are read from their shape | works; a better training and the documents are open | `claude/step-3-wrong-symbols` (0c04e59) |
| 4. Tables | started | `claude/step-4-tables` (nothing pushed yet) |
| 4. The reader wins back its lost points, better questions | started | `claude/step-4-reader` (nothing pushed yet) |
| All finished steps together | | `claude/intelligent-euler-v8ycip` (0c04e59) |

Each branch starts from the one before it. `main` (f2f3fd7) was not touched, and there is no pull request. The owner
decides what goes to `main`.

## The numbers so far

Articles that are only counted (`articles-test`, 65 articles; all numbers: [`results/article-bench.md`](results/article-bench.md)):

| | `main` | now (0c04e59) |
|---|---:|---:|
| Headings found | 77.9 % | 86.7 % |
| False headings | 163 | 135 |
| Paragraphs whole | 67.6 % | 74.8 % |
| Cells in their row | 83.8 % | 86.1 % |
| Tables with 90 % of their cells | 55.3 % | 60.4 % |
| Signs found (±, μ, ≤, Greek letters ...) | 83.1 % | 98.0 % |

The tests of 0c04e59 all pass, also in a fresh clone: 213 for the converter, 123 for the reader, 27 for the evaluation,
16 for the training, 83 for the bench.

## Step 1: done

* Headings of 427 articles: 80 % found before, 87 % after. False ones: 14 % before, 11 % after. 38 articles got better,
  none worse.
* The slowest article took 63 seconds, now 8, and the file is the same.
* A web PDF gave a file that the reader could not open. Font names are valid text now.
* 45 of 546 PDFs held text that nobody can see (394,886 characters, an older page behind a figure). It is left out. For
  the check 306 pages were drawn with and without it: not one pixel differs.
* The README had old numbers for the reader. They were measured again: R@1 0.72 (it said 0.78), R@5 0.93 (it said 0.95).
  The loss came with the table engine of October 2026 ([`results/reader-by-commit.md`](results/reader-by-commit.md)).

## Step 2: done

* The bench has 165 real articles: 100 to learn from and 65 that are only counted. One run takes half a minute.
* Lost spaces ("ofstudy"): words stuck together in the 100 articles went from 908 to 309.

## Step 3: what is done

* The program part (3fde308): a small network inside the converter looks at the drawn character. Strict rules decide. The
  conversion notes list each change. No download, no new library.
* The training (0c04e59): `python -m model.train_signs --fonts DIR`, and `--check` for a test on other articles.
* On 220 articles that the training never saw, only characters whose right sign is known: of 93 signs with a wrong code
  90 are right now, 3 are left as they were, 0 are wrong. Of 194 signs without a code 194 are right. One fault: in two
  of these articles a hyphen without a code becomes a minus (6 pictures) (`results/judge-c4.txt`).
* 546 PDFs before and after: 408 have the same text, 138 changed. No word was removed. Of the 427 articles 107 have more
  right signs, and none is worse in any number.
* One picture of each of 113 kinds of change was checked by eye. All are right but one: ⌈ ⌉ is read as [ ] in
  PMC6539097.1.

## Step 3: what is open

1. **Tests for six rules that no test held.** Five are written (commit daeb0d5, on the way to the branch). The sixth is
   "hidden text counts" in `rules/m_pdf.txt`. Every other rule was broken once on purpose, and a test failed.
2. **A better training.** The network has a class "another character". Letters that look like a Greek letter
   (к П Ф ф Г ĸ ϴ) must not be taught as "another character". Signs of the same shape must be one class: ‧ and ·, ⟵ and ←,
   ⟷ and ↔, ― and —, ∊ and ∈. And there are too many pictures of "another character": about 60 for each are enough.
3. **More signs or not?** `{ } ⌈ ⌉ ⌊ ⌋ ≪ ≫ ∥ ∧ ∨ ∩ ∪ ⊂ ⊃ ⊆ ⊇ ⊕ ⊗ ∅ ∀ ∃ ⊥ ↔ ⇒ ⇔`. The articles to learn from have only 36 pictures of them; all 36 were
   read right (checked by eye).
4. **The last training**, then: `--check`, the article part of the bench, the 546 PDFs, the time, and the documents (model
   card in `model/README.md`, `tests/bench/README.md`, the number of tests, the log in `docs/ROADMAP.md`).

Trial networks, on the same 220 articles (`results/judge-*.txt`):

| Network | Wrong code: right | Wrong code: left | No code: right | No code: left | Hyphen becomes minus |
|---|---:|---:|---:|---:|---:|
| in the branch (`c4`) | 90 | 3 | 194 | 0 | 6 |
| trial a, the same signs (`data/net-a.cpp`) | 89 | 4 | 194 | 0 | 2 |
| trial b, more signs (`data/net-b.cpp`) | 87 | 6 | 185 | 9 | 2 |

The 9 signs that trial b leaves are all degree signs.

## Step 4: why tables come next

Before step 1, HTPD was compared with another free program, PyMuPDF4LLM, on 36 articles:

| | HTPD | PyMuPDF4LLM |
|---|---:|---:|
| Headings found | 84.4 % | 78.0 % |
| Cells found | 72.3 % | 81.8 % |
| Tables with 90 % of their cells | 38.5 % | 51.3 % |

HTPD was better with headings and behind with tables.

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

## Tried and not used

* **A tiny model for headings.** The rules of today together with the model: F1 0.881 to 0.903 on 324 articles to learn
  from, 0.871 to 0.893 on 102 others. The model alone is worse than the rules (0.848 and 0.835). On the 102 articles the gain
  is not certain (95 % range -0.000 to +0.046) (`results/headings-with-a-tiny-model.txt`).
* **Training the re-ranker again** on files of today, search line by line, search by meaning: see
  [`results/reader-by-commit.md`](results/reader-by-commit.md).

## Rules of this work

* A test comes first and fails without the change. All tests pass before a commit. One topic for each commit.
* Never tune on test documents: the 65 articles of `articles-test`, the test questions of the evaluation.
* No document, and nothing made from it, goes into the repository.
