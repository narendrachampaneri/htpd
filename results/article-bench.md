# The article part of the bench, version by version (2026-12-22)

100 articles that may be looked at (`articles`) and 65 that are only counted (`articles-test`).
Made with `scripts/art_bench.sh`; printed again with `scripts/art_total.py`.

| Version | Part | Headings found | False headings | Paragraphs whole | Cells in their row | Tables 90 % right | Signs found | Extra signs |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| `main` (f2f3fd7) | articles | 83.6 % | 216 | 72.6 % | 78.8 % | 61.9 % | 83.9 % | 271 |
| after steps 1 and 2 | articles | 87.3 % | 195 | 75.0 % | 78.7 % | 61.9 % | 83.9 % | 140 |
| step 3, commit 3fde308 | articles | 87.3 % | 195 | 76.3 % | 79.4 % | 64.4 % | 98.4 % | 189 |
| `main` (f2f3fd7) | articles-test | 77.9 % | 163 | 67.6 % | 83.8 % | 55.3 % | 83.1 % | 157 |
| after steps 1 and 2 | articles-test | 86.7 % | 135 | 73.9 % | 83.8 % | 55.3 % | 83.1 % | 64 |
| step 3, commit 3fde308 | articles-test | 86.7 % | 135 | 74.8 % | 86.1 % | 60.4 % | 98.0 % | 107 |

Of how many: `articles` 1451 headings, 3299 paragraphs, 20550 cells, 239 tables, 6426 signs; `articles-test` 859, 2188,
15374, 159, 3097.

"Lost words" and "invented words" compare with `pdftotext`, not with the article:

| Version | Lost, articles | Invented, articles | Lost, articles-test | Invented, articles-test |
|---|---:|---:|---:|---:|
| `main` | 6355 | 7091 | 3415 | 3186 |
| after steps 1 and 2 | 15026 | 2630 | 7078 | 1858 |
| step 3, commit 3fde308 | 16067 | 3680 | 9172 | 2392 |

The lost words go up for two reasons, and neither is lost text. `pdftotext` also prints the hidden copies of older pages,
which HTPD leaves out since step 1. And it still has the wrong codes: a sign that HTPD reads from its shape counts as one
lost and one invented word.
