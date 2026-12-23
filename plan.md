# HTPD: plan for better accuracy

The plan of 2026-12-22, kept for reference. What is done and what is open today: STATE.md.
Not part of the project: AGENTS.md rule 12 keeps such files out of it.
Method: agent-skills (planning, small steps, tests first, speed, review) + the Karpathy guidelines.

## Assumptions
1. The owner said yes to the plan. The work is done on the branch `claude/intelligent-euler-v8ycip`, not on `main`.
2. It is also a yes to: HTPD corrects a wrong symbol when it is very sure, and notes each change.
3. No new library, no change of the file format in step 1, no release, no version change.
4. The owner decides what goes to `main`. No pull request unless asked.

## Rules for every task
Test first (it must fail without the fix) -> smallest fix -> all tests -> one commit.
Never worse: the 87 public benchmark PDFs, 103 + 324 real articles, 96 web PDFs.

## Step 1: fix what is broken (this session)

- [x] **T1 Unreadable file.** Font names in the conversion notes are always valid text.
      Done when: the web PDF that broke gives a file the reader opens; test fails without the fix.
- [x] **T2 Headings "1 | INTRODUCTION".** A bar between number and title is read as part of the numbering.
      Done when: test; more headings on real articles; no benchmark file changes.
- [x] **T3 Reference lists.** Entries of a numbered list of references are not headings.
      Must not touch real headings after a "References" chapter ("5 References", "6 Revision history").
      Done when: tests for both cases; more headings, fewer false ones on real articles.
- [x] **T4 Speed.** Shapes on a page are grouped without comparing every pair.
      One method for few, many, small and large shapes. Exactly the same groups as today.
      Done when: random test against the simple method; same files; slow article measured before/after.
- [x] CHECKPOINT: C++ tests, same_output, real articles.
- [x] **T5 Numbers.** Run the evaluation again; README takes its numbers from the new report.
- [x] **T6 Full check.** make + CMake without warnings, C++/Python tests, test_bench, bench compare,
      zoo, stress, sanitizer, real articles, web PDFs.
- [x] **T7** Read the whole diff once more as a reviewer. Push to the branch.

## Step 2: real articles as a permanent test
- [x] **T8** A fixed list of open-access articles (PDF + the publisher's own text), a small script that converts
      and scores them: headings, paragraphs, tables. Tests of the script need no internet.

## Step 3: symbols (needs step 2)
- [ ] The converter sees that a character has a broken or unlikely code and reads the drawn shape with a small
      network. Corrects only when very sure, notes every change. Weights are part of the program, no download.

## Step 4: tables, better questions, the lost reader points

## Risks
| Risk | Answer |
|---|---|
| A new rule removes real headings | A test for that exact case; count documents that get worse, not only the average |
| Tuned to science articles only | 87 benchmark PDFs (manuals, datasheets, Word, web) + 96 random web PDFs must not get worse |
| The faster method groups differently | Random test against the simple method, and every benchmark file compared byte by byte |

## Added while working (found by reading the results, not in the first plan)
- [x] **T3a Page headers on left and right pages.** A header that stands only on left (or right) pages is measured
      against those pages. Found because "860 | (names of the authors)" became a heading.
- [x] **T3b Hidden text.** Text nobody can see (outside the page, or cut away) is left out and counted in the notes.
      46 of 450 real articles have it, up to 37 % of the text: a whole page of an older draft behind a cropped figure.
      Careful: only when no letter of the piece is visible. Text cut off in part stays (rule 7).

## Working method added from google-research/harness2 (asked for by the owner while step 1 was running)
It is a research program (needs a paid Google Cloud account, Gemini/Codex agents, its own test tasks), so nothing of it
is installed. Its loop is used by hand for every rule: PROPOSE a few versions (one general, one made for the case) ->
PROBE all of them on the same documents -> COMPOSE only what the differences support ("keep it as it is" is a valid
answer) -> write the lesson down for the next rule. Where the program itself could fit later: tuning the reading rules
HTPD hands to an AI (step 4), with a paid model.
