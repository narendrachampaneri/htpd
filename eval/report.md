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
| B0 whole document | 133 | - | - | - | - | - | 0.000 | 0.000 | 0.991 | 46442 | 100.0 % | 0.0 |
| B1 chunks, BM25 | 133 | 0.351 | 0.748 | 0.838 | 0.506 | 0.514 | 0.000 | 0.000 | 0.811 | 2804 | 6.6 % | 0.5 |
| B3 HTPD sections, BM25 | 133 | 0.631 | 0.865 | 0.928 | 0.739 | 0.559 | 0.000 | 0.000 | 0.820 | 2252 | 5.4 % | 0.4 |

Bundles: aapcs64, riscv-debug. Run on 2026-12-22, Linux x86_64, Python 3.13.18.

### HTPD

| System | Questions | R@1 | R@5 | R@10 | MRR | Page | Not found | False not found | Answer in text | Tokens | Of whole | ms/question |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| HTPD reader (words, tree, re-ranker) | 133 | 0.721 | 0.928 | 0.955 | 0.822 | 0.640 | 0.955 | 0.009 | 0.856 | 2468 | 6.0 % | 19.1 |
| HTPD reader without the re-ranker | 133 | 0.658 | 0.892 | 0.928 | 0.757 | 0.622 | 0.955 | 0.009 | 0.838 | 2463 | 6.0 % | 7.5 |

Bundles: aapcs64, riscv-debug. Run on 2026-12-22, Linux x86_64, Python 3.13.18.

## Split: tune

### Baselines

| System | Questions | R@1 | R@5 | R@10 | MRR | Page | Not found | False not found | Answer in text | Tokens | Of whole | ms/question |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| B0 whole document | 121 | - | - | - | - | - | 0.000 | 0.000 | 1.000 | 65325 | 100.0 % | 0.0 |
| B1 chunks, BM25 | 121 | 0.371 | 0.876 | 0.959 | 0.565 | 0.701 | 0.000 | 0.000 | 0.907 | 2687 | 7.0 % | 0.6 |
| B3 HTPD sections, BM25 | 121 | 0.763 | 0.938 | 0.979 | 0.839 | 0.701 | 0.000 | 0.000 | 0.907 | 2827 | 5.8 % | 0.6 |

Bundles: aaelf64, riscv-priv. Run on 2026-12-22, Linux x86_64, Python 3.13.18.

### HTPD

| System | Questions | R@1 | R@5 | R@10 | MRR | Page | Not found | False not found | Answer in text | Tokens | Of whole | ms/question |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| HTPD reader (words, tree, re-ranker) | 121 | 0.876 | 0.979 | 0.979 | 0.920 | 0.804 | 0.958 | 0.000 | 0.948 | 2343 | 6.1 % | 19.0 |
| HTPD reader without the re-ranker | 121 | 0.804 | 0.928 | 0.969 | 0.862 | 0.773 | 0.958 | 0.000 | 0.918 | 2330 | 6.0 % | 21.5 |

Bundles: aaelf64, riscv-priv. Run on 2026-12-22, Linux x86_64, Python 3.13.18.
