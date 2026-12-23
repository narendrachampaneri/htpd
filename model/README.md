# The re-ranker - model card

The reader finds about 20 candidate sections for a question by word search
and the tree of titles (`docs/READER.md`). The re-ranker puts the best of
them first.

## What it is

Five very small neural networks (`reader/htpd_reader/rerank.py`, weights in
`reader/htpd_reader/rerank.json`, a few kilobytes): one hidden layer of 2
units each, their scores averaged. They look at 19 numbers a person would
also look at:

* the ranks the section got from word search, the tree and their fusion;
* how much of the question (weighted by how rare its words are) the
  section holds, and how much its best single line or table row holds -
  word for word, and by the stems of the words ("interrupts" for
  "interrupt"); a table row counts with the names of its columns and the
  merged cells it lies under;
* its best single line when a long line counts less: a table row that holds
  a whole description has a word of many questions by chance;
* whether a cell of a table is just what the question names;
* whether the specific terms of the question (register names, acronyms)
  and its word pairs stand in it;
* how much of the question its title holds and how much of its title the
  question holds, whether the question names its number, its length, its
  depth, whether it is a list of contents.

Running it needs only the Python standard library and a few milliseconds
per question, so the command line, the MCP server and the skill all use
it. It never changes the "not found" rule, a section the question names
stays first, and without word search it is not used. Without
`rerank.json` (or with `Settings(rerank=False)`) the reader keeps the order
of the retriever.

## Training

```sh
eval/get_docs.sh && eval/get_docs.sh --list model/docs.list   # the documents
PYTHONPATH=reader:. python3 -m model.train_reranker $(for n in riscv-isa riscv-sbi riscv-psabi \
  riscv-plic devicetree openrisc pulpino pulpissimo neorv32 zipcpu wishbone bbb-srm; do
  echo eval/bundles/$n.htpd; done)                            # add --leave-one-out to measure instead
```

* numpy only, about 1 minute on a CPU, no GPU; the same files give the same
  weights, byte for byte;
* 12 public manuals (below), all converted with the current converter;
* the 374 written questions (below) and about 4 500 made by rules
  (`model/questions.py`: a section title, a row and column of a table, a
  technical term that stands in few sections); a rule makes no question that
  two sections answer alike. A written question counts three times a rule
  question, a title question a third. The 4 382 whose right section is among
  the 20 candidates teach;
* test and tuning documents are refused by name and by the SHA-256 of their
  PDF;
* the loss is listwise: the right section must get the highest score among
  the candidates of its question. A question that needs two sections has two
  right ones; a section that holds the same words of the answer as the right
  one is neither right nor wrong.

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

### How it was chosen

On the tuning split and on manuals held back from the training:
`--leave-one-out` holds back each training document in turn (the two PULP
manuals share text and go together), trains on the others and measures the
written questions of the one held back. Chosen this way: the size of the
networks (2 hidden units; 4 and 16 were no better on the manuals held back
and worse on the tuning split), the length of the training, the five numbers
that are new, the weight of the written questions. One or two questions more or
less are chance: another seed changes as much. Then the test split was measured
once.

The networks before these had 16 units and 14 numbers and were trained on
questions made by rules only, on files of an older converter. On the written
questions of the new manuals they put the right section first less often than
word search alone.

## Numbers

From `eval/report.md`, 133 test questions on two public manuals:

| | R@1 | R@5 | MRR | Page | Answer in the text |
|---|---|---|---|---|---|
| without the re-ranker (`htpd-words`) | 0.658 | 0.928 | 0.771 | 0.613 | 0.892 |
| with the re-ranker (`htpd-rerank`, the default) | 0.766 | 0.955 | 0.850 | 0.676 | 0.919 |

111 of the questions have an answer in the manuals, so one question is 0.009,
and chance alone moves such a value: the 95 % range is about 0.08 up and down
for the first column and 0.04 for the second.

"Not found" is the same with and without it.

## Limits

* Twelve training manuals, all technical references in English, ten of them
  about processors and buses. Other kinds of documents (books, slides, forms)
  were not in its training.
* The written questions come from an AI model and no person has checked them.
* It only orders what word search found. A question whose words the document
  does not use ("laptop" where the manual says "PC") often does not get its
  section among the 20 candidates.
