# The re-ranker - model card

The reader finds about 20 candidate sections for a question by word search
and the tree of titles (`docs/READER.md`). The re-ranker puts the best of
them first.

## What it is

Five small neural networks (`reader/htpd_reader/rerank.py`, weights in
`reader/htpd_reader/rerank.json`, a few kilobytes): one hidden layer of 16
units each, their scores averaged. They look at 14 numbers a person would
also look at:

* the ranks the section got from word search, the tree and their fusion;
* how much of the question (weighted by how rare its words are) the
  section holds, and how much its best single line or table row holds;
* whether the specific terms of the question (register names, acronyms)
  and its word pairs stand in it;
* how much of the question its title holds, whether the question names its
  number, its length, its depth, whether it is a list of contents.

Running it needs only the Python standard library and a few milliseconds
per question, so the command line, the MCP server and the skill all use
it. It never changes the "not found" rule, a section the question names
stays first, and without word search it is not used. Without
`rerank.json` (or with `Settings(rerank=False)`) the reader keeps the order
of the retriever.

## Training

```sh
python -m model.train_reranker eval/bundles/riscv-isa.htpd private/bundles/more.htpd ...
```

* numpy only, about 2 minutes on a CPU, no GPU;
* about 2 700 questions made by rules (`model/questions.py`: a section
  title, a row and column of a table, a technical term that stands in few
  sections) from three training manuals: the RISC-V unprivileged ISA
  (`riscv-isa` in `eval/docs.list`), an Arm architecture reference manual
  and an NXP KM34 data sheet (both converted with HTPD and kept in
  `private/`, never committed);
* test and tuning documents are refused by name and by the SHA-256 of their
  PDF, and a manual whose text overlaps a tuning manual was left out;
* the loss is listwise: the right section must get the highest score among
  the candidates of its question.

### Questions in people's own words

Real questions do not use the words of a title. `model/train_questions/`
holds 374 questions written for the training documents only, one file per
document, in the form of `eval/questions/` (the answer word for word, its
sections and pages; `eval/questions.py`). They were written by an AI model
(`author` is `claude`) after it read the section, as an engineer would ask -
a fact, a value of a table, a symptom, a few that need two sections - and no
person has checked them (`checked` is false).

`model/docs.list` names the documents: ten public manuals of hardware and
software interfaces and one board manual, each with its link, SHA-256,
licence and version; `riscv-isa` stands in `eval/docs.list`. Get them and
check the questions:

```sh
eval/get_docs.sh --list model/docs.list   # PDFs and bundles, never committed
PYTHONPATH=reader:. python3 -m model.check_questions
```

The check opens every bundle and wants the section of every question to
exist and to hold the exact words of its answer. A question about a test or
tuning document is refused.

Chosen on the tuning split: the network size, the training manuals (a C
book and a Python book made it worse on hardware manuals and were left
out), the weight of title questions (0.3). Then the test split was measured
once.

## Numbers

From `eval/report.md`, 133 test questions on two public manuals:

| | R@1 | R@5 | MRR | Page | Answer in the text |
|---|---|---|---|---|---|
| without the re-ranker (`htpd-words`) | 0.658 | 0.892 | 0.757 | 0.622 | 0.838 |
| with the re-ranker (`htpd-rerank`, the default) | 0.721 | 0.928 | 0.822 | 0.640 | 0.856 |

"Not found" is the same with and without it.

## Limits

* Three training manuals, all technical references in English. Other kinds
  of documents (books, slides, forms) were not in its training.
* The questions it learns from are made by rules, not written by people;
  questions in a user's own words differ from them.
