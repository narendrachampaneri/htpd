# HTPD evaluation report

Written by `python -m eval report` from `eval/results/`. Never edit by hand.

Recall@k: a gold section is among the first k. MRR: mean of 1/rank of the first gold section.
Page: the first page the system points to is a gold page. Not found: share of questions
about things the document does not hold that get "not found". False not found: share of
questions the document does answer that still get "not found" (lower is better). Answer in text:
share of answerable questions whose exact answer stands in the text handed to the AI. Tokens: words and
punctuation marks handed to the AI (one measure for all systems); "of whole" is the
share of the whole document.

## Split: test

### Baselines

| System | Questions | R@1 | R@5 | R@10 | MRR | Page | Not found | False not found | Answer in text | Tokens | Of whole | ms/question |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| B0 whole document | 133 | - | - | - | - | - | 0.000 | 0.000 | 0.991 | 46449 | 100.0 % | 0.0 |
| B1 chunks, BM25 | 133 | 0.351 | 0.748 | 0.838 | 0.506 | 0.514 | 0.000 | 0.000 | 0.811 | 2803 | 6.6 % | 0.5 |
| B3 HTPD sections, BM25 | 133 | 0.631 | 0.865 | 0.928 | 0.739 | 0.559 | 0.000 | 0.000 | 0.820 | 2252 | 5.4 % | 0.3 |

Bundles: aapcs64, riscv-debug. Run on 2026-12-23, Linux x86_64, Python 3.13.18.

### HTPD

| System | Questions | R@1 | R@5 | R@10 | MRR | Page | Not found | False not found | Answer in text | Tokens | Of whole | ms/question |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| HTPD reader (words, tree, re-ranker) | 133 | 0.784 | 0.955 | 0.982 | 0.862 | 0.685 | 0.955 | 0.009 | 0.919 | 2455 | 5.9 % | 10.4 |
| HTPD reader without the re-ranker | 133 | 0.658 | 0.928 | 0.973 | 0.771 | 0.613 | 0.955 | 0.009 | 0.892 | 2441 | 5.9 % | 6.1 |

Bundles: aapcs64, riscv-debug. Run on 2026-12-23, Linux x86_64, Python 3.13.18.

## Split: tune

### Baselines

| System | Questions | R@1 | R@5 | R@10 | MRR | Page | Not found | False not found | Answer in text | Tokens | Of whole | ms/question |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| B0 whole document | 121 | - | - | - | - | - | 0.000 | 0.000 | 1.000 | 65877 | 100.0 % | 0.0 |
| B1 chunks, BM25 | 121 | 0.381 | 0.887 | 0.948 | 0.576 | 0.691 | 0.000 | 0.000 | 0.928 | 2668 | 7.0 % | 0.3 |
| B3 HTPD sections, BM25 | 121 | 0.763 | 0.938 | 0.979 | 0.839 | 0.701 | 0.000 | 0.000 | 0.907 | 2858 | 5.8 % | 0.3 |

Bundles: aaelf64, riscv-priv. Run on 2026-12-23, Linux x86_64, Python 3.13.18.

### HTPD

| System | Questions | R@1 | R@5 | R@10 | MRR | Page | Not found | False not found | Answer in text | Tokens | Of whole | ms/question |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| HTPD reader (words, tree, re-ranker) | 121 | 0.907 | 0.979 | 0.979 | 0.940 | 0.825 | 0.958 | 0.000 | 0.969 | 2276 | 5.8 % | 14.7 |
| HTPD reader without the re-ranker | 121 | 0.845 | 0.948 | 1.000 | 0.893 | 0.804 | 0.958 | 0.000 | 0.938 | 2260 | 5.7 % | 8.8 |

Bundles: aaelf64, riscv-priv. Run on 2026-12-23, Linux x86_64, Python 3.13.18.
