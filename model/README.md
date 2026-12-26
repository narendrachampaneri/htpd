# The neural networks of HTPD

| Network | What it does | Where it runs | Model card |
|---|---|---|---|
| **Search network** | Finds the passages that answer a question | `htpd ask` and `htpd mcp` | [`search/README.md`](search/README.md) |
| **Sign network** | Reads a sign from its shape when its code in the PDF is wrong | `htpd convert` | [below](#the-network-that-reads-signs---model-card) |
| **Re-ranker** | Puts the best section first | the reader in Python | [below](#the-re-ranker---model-card) |

All of them run on a normal processor, without a library, a graphics card or the internet.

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
  question, a title question a third. The 4 396 whose right section is among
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
| without the re-ranker (`htpd-words`) | 0.658 | 0.928 | 0.771 | 0.613 | 0.901 |
| with the re-ranker (`htpd-rerank`, the default) | 0.784 | 0.955 | 0.862 | 0.685 | 0.928 |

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


# The network that reads signs - model card

Many PDFs print signs such as `±`, `°`, `≤` or a Greek letter with a font of
their own and store them as another character or without a code
(`docs/INTERNALS.md`, "Signs with a wrong code"). This network says which
character a picture shows. The rules in `src/signs.cpp` decide what is done
with that.

## What it is

* What goes in: the drawn character, 24 x 24 grey values
  (`include/htpd/signs.hpp`).
* Two layers look at it through small windows (5 x 5 and 3 x 3 places), a
  third one of 96 numbers weighs all of it, and out comes how likely each of
  257 characters is: letters, digits, marks, the signs that may be
  written, and "any other character".
* 110 994 weights of one byte, as text in `src/signs_net.cpp`. They are a
  part of the converter: no file to load, no library, no download, no
  graphics card.

## Training

```sh
make build/cut_signs
python -m model.train_signs --fonts DIR     # downloads the articles, writes src/signs_net.cpp
make build/htpd build/cut_signs             # with the new network
python -m model.train_signs --check         # articles that it did not learn from
```

* numpy, and reportlab to print the fonts. About half an hour on four processors,
  no GPU, and 2.1 GB of articles to download.
* **924 scientific articles** (`signs.list`: a random sample with a free
  licence, CC BY or CC0). What a picture shows is taken from the text of the
  publisher (XML), never from the codes of the PDF, which can be wrong: the
  eight characters before and behind it must be the same in both.
* **The characters of free TrueType fonts**, for the signs that are rare in
  articles. Here: 622 files from 33 packages of Ubuntu 24.04 (`apt-get
  download`, then `dpkg-deb -x`), `fonts-` and:
  anonymous-pro, cardo, cascadia-code, cmu, comfortaa, croscore,
  crosextra-caladea, crosextra-carlito, dejavu-core, dejavu-extra,
  firacode, freefont-ttf, hack, ibm-plex, jetbrains-mono, lato,
  liberation, monofur, mononoki, montserrat, noto-core, open-sans,
  paratype, play, quicksand, roboto-unhinted, sil-andika, sil-charis,
  sil-doulos, sil-gentium, symbola, ubuntu, vollkorn.
* It learns twice. The second time it also learns from the signs of formulas
  that the first network does not find unlikely (`examples` in
  `train_signs.py`).
* None of the test articles of `tests/bench` is among them; a test sees to
  that. The 220 articles for `--check` are others again.

## Numbers

Characters whose code in the PDF is wrong or missing, against the text of the
publisher. A character counts once per article, font, code and look.

| | right sign | left as it was | another sign |
|---|---:|---:|---:|
| 220 articles it never saw: signs with a wrong code | 90 | 3 | 0 |
| the same: signs without a code | 194 | 0 | 0 |
| 924 articles it learned from: signs with a wrong code | 322 | 71 | 0 |
| the same: signs without a code | 1 416 | 0 | 0 |
| all of them: characters that are not in the list of signs | - | 381 | 12 |

The 12 look like the sign that is written for them (`△` as `Δ`, `▪` as `•`).
Of 22 023 characters with a right code in the same small fonts none was changed.
What this gives in whole documents: `docs/INTERNALS.md`.

## Limits

* It has seen scientific articles in English and fonts for Latin, Greek and
  Cyrillic text. It knows no letters of other scripts: they are "any other
  character", and nothing is written for them.
* It only reads what the converter may write (`kSigns`). For another sign:
  add it there and train again.
* The network in the program was made by an earlier version of this recipe: it
  also saw printed characters that no article has. Three runs of the recipe as
  it is now, with different random starts, read 83, 85 and 88 of the 93 signs
  instead of 90, and none wrong. So train again only for a reason, such as a
  new sign, and compare with `--check` before you keep the result.
