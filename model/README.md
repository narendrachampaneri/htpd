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


# The network that reads signs - model card

Many PDFs print signs such as `±`, `°`, `≤` or a Greek letter with a font of
their own and store them as another character or without a code
(`docs/CONVERTER.md`, "Signs with a wrong code"). This network says which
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
What this gives in whole documents: `docs/CONVERTER.md`.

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
