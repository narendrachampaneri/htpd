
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
  @@CLASSES@@ characters is: letters, digits, marks, the signs that may be
  written, and "any other character".
* @@WEIGHTS@@ weights of one byte, as text in `src/signs_net.cpp`. They are a
  part of the converter: no file to load, no library, no download, no
  graphics card.

## Training

```sh
make build/cut_signs
python -m model.train_signs --fonts DIR     # downloads the articles, writes src/signs_net.cpp
make build/htpd build/cut_signs             # with the new network
python -m model.train_signs --check         # articles that it did not learn from
```

* numpy, and reportlab to print the fonts. @@MINUTES@@ on four processors,
  no GPU, and @@GB@@ of articles to download.
* **924 scientific articles** (`signs.list`: a random sample with a free
  licence, CC BY or CC0). What a picture shows is taken from the text of the
  publisher (XML), never from the codes of the PDF, which can be wrong: the
  eight characters before and behind it must be the same in both.
* **The characters of free TrueType fonts**, for the signs that are rare in
  articles. Here: 622 files from 33 packages of Ubuntu 24.04 (`apt-get
  download`, then `dpkg-deb -x`): @@FONTS@@.
* It learns twice. The second time it also learns from the signs of formulas
  that the first network does not find unlikely (`examples` in
  `train_signs.py`).
* None of the test articles of `tests/bench` is among them; a test sees to
  that. The 220 articles for `--check` are others again.

## Numbers

@@NUMBERS@@

## Limits

* It has seen scientific articles in English and fonts for Latin, Greek and
  Cyrillic text. It knows no letters of other scripts: they are "any other
  character", and nothing is written for them.
* It only reads what the converter may write (`kSigns`). For another sign:
  add it there and train again.
* A second training gives slightly other numbers: about @@NOISE@@.
