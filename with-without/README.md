# Claude with and without HTPD (2026-12-24)

Does HTPD help Claude? The same questions, the same model (Claude Opus 5.6, medium effort), new separate sessions.

## Result

| One question about a 119-page manual | Tokens | Price (API list) | Time |
|---|---:|---:|---:|
| whole `.htpd` file with pictures (the default of `--single`) | 487,268 | 1.95 $ (calculated) | - |
| whole `.htpd` file, `--figures off` | 174,077 | 0.70 $ (calculated) | - |
| plain text of the PDF in the chat | 100,866 | 0.40 $ | 1.4 s |
| HTPD plugin in Claude Code (mean of 2) | 49,560, most of it from the cache | 0.077 $ | 5.7 s |
| PDF file and Claude's own tools (mean of 2) | 31,311, most of it from the cache | 0.056 $ | 4.2 s |
| only the output of `htpd-read ask --context` in the chat (mean of 20) | 7,553 | 0.031 $ | 1.1 s and 0.6 s for the search |

| Test | Without HTPD | With HTPD |
|---|---|---|
| 20 questions about the manual, Opus | text 20/20 twice; PDF file 20/20 twice (19 and 23 s) | plugin 20/20 twice (22 and 20 s); whole file without pictures 20/20; picked parts 20/20 |
| the same, Haiku 5.5 | text 20/20; PDF file 60/60 in 3 runs (37 to 55 s) | plugin 58/60 in 3 runs (27 to 34 s, price a third lower); picked parts 20/20; whole file with pictures 18/20 |
| 72 cells of difficult tables (14 articles) | Opus 72, Haiku 70 | Opus 72, Haiku 70 |
| 27 values with signs, from 5 PDFs with wrong signs in their text | Opus 27; Haiku 16 of 20 | Opus 27; Haiku 17 of 20 |
| 6 questions about a drawing | text 0/6; PDF file 6/6 three times (12 to 19 s) | plugin 6/6 three times (9 to 13 s) |

So: no gain in right answers with a strong model, no gain in time. The gain is the search: only the picked parts go to
the AI, 13 times cheaper than the text of the PDF in the chat. The whole file in a chat is a loss.

The two misses of the plugin are "Who wrote the RISC-V Debug Specification?": the short answer of `ask` shows five wrong
lines, the text of `--context` has the names. Haiku refused one of the five articles with signs (both ways), so it has 20.

What makes the file big (393,000 characters without pictures): lists of links 17 %, the line of each section 11 %.
Without both it needs 119,968 tokens, and Opus was still right on 20 of 20.

## Proposed changes, in this order

1. "Pick the parts" as the main function for chats, also on a phone.
2. A slim single file for chats: no pictures, no link lists, short section lines.
3. The plugin answers a question in one step (now: skill, tool search, call).
4. The search for "Who wrote it?".

## Open

The owner's own document reached the session only as text (the app turns a PDF into text). The half without HTPD is done:
20 of 20 right, 313,833 tokens. For the other half the PDF file is needed. Its questions are not stored here (licence).

## How to run it again

| Script | Does |
|---|---|
| `ab_make.py` | draws 20 questions of the test split with a fixed seed, writes the key and the prompts |
| `ab_iso.sh PROMPT RUN FILE\|- yes\|no [MODEL]` | one separate session: own empty `/tmp`, cannot see the repository; `yes` loads the plugin |
| `ab_show.py RUN...`, `ab_cmp.py manual RUN...` | time, tokens, price; the answers beside the key |
| `tab_make.py`, `tab_run.py AD MODEL TAG`, `tab_grade2.py AD TAG` | cells of tables; the key is the publisher's file. A = text of the PDF, D = HTPD |
| `signs_find.py`, `gap_make.py`, `gap_run.py MODEL TAG` | PDFs with wrong signs, sentences with a gap |
| `pack.py MODEL TAG` | only the parts that the reader picks |
| `drawing_questions.json` | the 6 questions about Figure 2 of the manual |

The paths at the top of the scripts are those of the session. Two sessions with tools must not share `/tmp`: in the first
round one overwrote the file of the other, and both runs were thrown away.
