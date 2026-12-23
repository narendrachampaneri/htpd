# The reader's score with the files of different converters (2026-12-22)

The same reader and the same 133 test questions, the files made by the converter of each commit
(`scripts/hist_build.sh COMMIT`, then `ev/run_eval_b.py htpd-rerank test FOLDER NAME`).

| Converter of commit | Right section first (R@1) | Among the first five (R@5) | Right page | Answer in the text |
|---|---:|---:|---:|---:|
| 9f6a925 (2026-10-23) | 0.784 | 0.946 | 0.640 | 0.856 |
| 42bcefd | 0.784 | 0.946 | 0.658 | 0.856 |
| 2b57ca1 | 0.775 | 0.946 | 0.649 | 0.856 |
| e9757d5 (2026-10-24) | 0.775 | 0.946 | 0.649 | 0.856 |
| 1e4085b (table engine) | 0.721 | 0.928 | 0.640 | 0.856 |
| f2f3fd7 (`main`) | 0.721 | 0.928 | 0.640 | 0.847 |

So the loss came with the new table engine. 0.054 are 6 of the 111 questions that have an answer.

Training the re-ranker again was tried twice, measured on the 121 tuning questions:

| Weights | R@1 | R@5 |
|---|---:|---:|
| of today | 0.876 | 0.979 |
| trained on the one public training manual (`riscv-isa`) | 0.845 | 0.979 |
| the same and 60 scientific articles | 0.835 | 0.959 |

Both are worse than today. The two other manuals of the first training are not public.

Two other ways to search were tried on the questions that have an answer (97 for tuning, 111 for the test):

| Way | Questions | R@1 | R@5 | Right page |
|---|---|---:|---:|---:|
| today | tuning | 0.876 | 0.979 | 0.804 |
| and line by line, weight 0.15 (`ev/passage2.py`) | tuning | 0.876 | 0.979 | 0.845 |
| and line by line, weight 0.5 | tuning | 0.845 | 0.979 | 0.814 |
| and by meaning, weight 0.35 (`ev/sem.py`) | tuning | 0.876 | 0.979 | - |
| today | test | 0.721 | 0.928 | - |
| only by meaning | test | 0.523 | 0.838 | - |
| and by meaning, weight 0.35 | test | 0.748 | 0.937 | - |

Search by meaning puts 5 more test questions right in the first place and 2 fewer. It needs a language model of 83 MB
and one more library. HTPD does without both, so it is not used.
