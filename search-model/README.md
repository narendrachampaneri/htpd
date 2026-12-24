# The search model of HTPD (in work, 2026-12-24)

Goal: any AI (or person) asks a PDF in its own words and reads only the few lines that answer. No GPU, no network, no
other library. The program is `htpd ask` (branch `claude/step-7-ask`), the small file for chats is `convert --md`
(branch `claude/step-6-markdown`).

## Why

The reader of today compares words. The text it hands over holds the answer for 97 % of the questions that use the words
of the document, but only for 43 % of 374 questions in people's own words; for 36 % it wrongly says "not found".

## How it works

1. Passages of about 70 words and signs (`passages_m.py`: short lines of a section stand together).
2. Candidates: the best 100 of a word search and the best 100 by a table of word vectors ("finder").
3. A tiny BERT reads the question with each candidate and hands on the best, a larger one (6 layers of 384) decides.
4. The best passages up to 700 words and signs, with their pages.

A big free network is the teacher (`gte-reranker-modernbert-base`): among 40 candidates it puts the right place in the
first five for 89 % of the natural questions (word search 56 %).

## Results so far (12 manuals that are held out from the training)

| | answer in 700 words and signs, natural questions |
|---|---:|
| reader of today (374 questions, 1,772 words and signs) | 43 % |
| candidates in their order, no network (374) | 54 % |
| ms-marco-MiniLM-L6-v2 as it is (130) | 65 % |
| the same after 1,402 training questions (130) | 68 % |
| the teacher on all candidates (46) | 74 % |

The tiny network got worse with 793 questions (0.42 to 0.35 in the first five): it needs far more examples.

## Files

| File | Does |
|---|---|
| `passages_m.py`, `bm.py`, `wp.py`, `bert.py` | passages, word search, word pieces, the network: the reference for the C++ program |
| `label.py`, `teach.py` | the teacher gives scores to about 17 passages of each question (`PM=1` for the joined passages) |
| `train.py` | teaches a judge; `--hold` names the documents that stay out (`hold.txt`) |
| `train_finder.py`, `evalf.py` | the table of word vectors |
| `evalj.py` | the whole way on the natural and the tuning questions |
| `mkmodel.py`, `mk2.py` | writes the file that the program reads |
| `question-scripts/`, `questions/` | how the questions were made; the questions about free manuals and articles; the scores of the teacher for them |

`questions/blind-a.jsonl.gz` is the hidden test. **Nobody looks into it**, it is only counted, once, at the end. The
questions about PDFs of unknown licence are not in the repository.

## Models it starts from (all may be used and changed freely)

`cross-encoder/ms-marco-MiniLM-L6-v2` and `cross-encoder/ms-marco-TinyBERT-L2-v2` (Apache-2.0),
`minishlab/potion-base-8M` (MIT), teacher `Alibaba-NLP/gte-reranker-modernbert-base` (Apache-2.0). The questions were
written by Claude (Haiku for training, Sonnet for the hidden test).

## Next

1. Finder and six-layer network on all 8,006 questions, then the tiny one from the scores of the large one.
2. The hidden test, once. Then `model/htpd-search.bin` into `claude/step-7-ask`.
3. Plugin and MCP: one step for one question. Score table against other free tools. README.
