# Work files (never merge this branch)

This branch holds the small tools, lists, notes and results of the work on better accuracy that started on 2026-12-22.
It is a **copy for safety**: with it the work can go on from another computer.

* It has nothing to do with the code of HTPD. It shares no history with `main` and must **never be merged**.
  AGENTS.md, rule 12, keeps such files out of the project. That is why they have a branch of their own.
* The real work is on the branches `claude/step-1-...`, `claude/step-2-...` and so on.
* The tools here are quick and rough. Most of them have no tests. The tools that everybody needs are in the project:
  `tests/bench/`, `eval/`, `model/`.

**Where things stand and what is open: [`STATE.md`](STATE.md).** The first plan: [`plan.md`](plan.md).

## What is in it

| Folder | What |
|---|---|
| `scripts/` | the tools (Python and shell), see the tables below |
| `rules/` | lists of lines to break on purpose, for `mutants.sh` and `py_mutants.py` |
| `lists/` | names of the test documents, so that they can be downloaded again; fonts; Python packages |
| `results/` | small results: tables, counts, logs of trainings |
| `data/` | two networks of trials (step 3). The network in use is `src/signs_net.cpp` of the project |
| `dbg/` | 28 small C++ programs, most of them look into a PDF with PDFium |
| `patches/` | changes of the converter that were only tried, see below |
| `ext/` | the header `signs.hpp` with a longer list of signs, for a trial |
| `ev/` | trials with the reader (questions and answers) |
| `with-without/` | the test of Claude with and without HTPD: scripts, results, limits |
| `search-model/` | the search model of `htpd ask`: how it is trained, questions, results. `final/`: the trials that chose the last network, and how it was measured |
| `front-page/` | small tools for the front page, the pull request, commits in small parts, and for comparing the headings of two converters (`heads.py`, `sum.py`) |

**Not in it, on purpose:** the articles, PDFs, fonts, converted files, pictures and big training data (more than 3 GB).
This repository is public, and the documents belong to their authors. Everything can be made again, see "Set up the
work place".

## The tools

They expect the project in `/home/user/htpd` and this branch in `/tmp/htpd-work`. `BINARY` is a converter, for example
`/home/user/htpd/build/htpd`. `DIR` is a folder with one folder for each document, for example `data/pmctrain`.

**Is a new converter better or worse?**

| Script | What it does |
|---|---|
| `art_bench.sh BINARY TAG` | the article part of the bench (165 articles, half a minute); prints the totals |
| `art_total.py TAG...` | prints the totals of earlier runs again |
| `convert_with.sh BINARY NAME DIR...` | converts all documents of the folders to `NAME.htpd`, 4 at a time, no pictures, no OCR |
| `what_changed.py OLD NEW DIR...` | **the most useful one:** what does NEW write differently from OLD? For test articles it only counts |
| `new_score.py NAME` | the numbers of the bench for all 427 articles with known text |
| `score_diff.py` | which articles got better, which got worse |
| `compare.py OLD NEW` | headings of two versions against the text of the publisher |
| `speed.sh BINARY...` | seconds for 100 articles, best of 3 rounds |
| `fig_pair.sh OLD NEW DIR...` | time with pictures, and: is the file the same? |
| `hist_build.sh COMMIT` | builds the converter of an old commit and converts the five manuals of the evaluation |
| `asan_dir.sh PDF` | converts one PDF with a build that finds memory errors |
| `readme_numbers.py` | writes the numbers of the evaluation into the README files (never by hand) |

| `score_pmc2.py DATA NAME FILE` | one count for HTPD and another program (`other_tool.py` runs it): `a.htpd` or `layout.md` |
| `row_loss.py DOC OLD NEW` | which rows of the publisher's tables are found less in NEW, with both rows |
| `false_rows.py OLD NEW` | rows of the files that stand in no table of the publisher |
| `text_as_table.py OLD NEW` | running text that became rows of a table: the score does not see this |
| `signs_docs.sh BINARY NAME` | only the 180 articles with signs (19 s) |
| `make_flyers.py`, `flyers.sh BINARY` | headings in 259 decorative fonts: how many are damaged (27 s) |
| `cpu.py ROUNDS BINARY...` | processor time for 100 articles |
| `cpu_old_new.py OLD,NEW FILE...` | the same for any PDFs, the two programs in turns |
| `py_tests.sh [DIR]` | all Python tests, three parts at once |
| `asan_build.sh SOURCE`, `fuzz_mutate.py SEED COUNT PDF` | the build that finds memory errors, and damaged PDFs for it |
| `show_eval.py FILE...` | one line for each result of the evaluation of the reader |

**Does every rule have a test?**

| Script | What it does |
|---|---|
| `mutants.sh FILE CASES` | breaks one line of a C++ file at a time, in a copy, and runs the tests. A test must fail each time |
| `py_mutants.py CASES` | the same for the Python files of the bench |

`FILE` is a path in the project, for example `src/signs.cpp`. `CASES` is a list from `rules/`: name, old text and new
text with a tab between them. The case `control` changes only a comment, so there no test may fail. A list fits the code
of its day: when the script says `TEXT NOT FOUND`, the line looks different now.

**Faults in the text**

| Script | What it does |
|---|---|
| `word_faults.py NAME` | words that differ from the article only by a hyphen or a missing space |
| `hyphen_rules.py` | how safely a word broken at the end of a line can be put together |
| `joined_words.py OLD NEW FOLDER` | every word that NEW joins and OLD does not, against the publisher's text |
| `same.py OLD NEW [--fig] FILE...` | converts the PDFs with both programs and shows the lines that differ |
| `turned_figure.py FILE` | makes a page that is stored turned, with a picture at its right side |
| `space_check.py`, `gap_label.py`, `spaces.py` | lost spaces: is each space that comes back also in the article? |
| `hidden.py`, `lost_words.py`, `lost_where.py` | text that nobody can see; is every word that can be seen still there? |
| `table_fail.py DIR FROM TO COUNT` | tables of which only a part was found, to look at the reasons |
| `symbols.py` | signs such as ± and μ: how many of the article are in the file |
| `turned.py`, `seps.py`, `barheads.py`, `wild_stats.py` | turned pages; signs between number and title; web PDFs in numbers |

**Signs with a wrong code (step 3), in use now**

| Script | What it does |
|---|---|
| `try_data.py learn`, `check` or `fonts` | makes the examples and stores them in `data/new-*.pkl` |
| `train_try.py TAG [more=SIGNS] [other=N] [rounds=2]` | trains one network with these examples (about 20 minutes for 2 rounds) |
| `judge_net.py NET.cpp TAG check` | **judges a network with the rules of the converter:** right, wrong and left signs. `EXT=1` uses the longer list of signs, `MANY=n` shows more |
| `show_read.py`, `sheet_kinds.py`, `sheet_changes.py` | sheets of pictures, to check the changes by eye |
| `other_like.py`, `rivals.py`, `lost_p.py` | which characters a network mixes up, and how certain it is |
| `ex_fonts.py`, `count_math.py`, `pieces.py` | how many examples there are, by font and by sign |

**Signs, the first research** (old data format, only for reading): `net.py`, `conv.py`, `net_check.py`, `curve.py`,
`rules.py`, `rules2.py`, `one_rule.py`, `lost_rule.py`, `missed.py`, `unsure.py`, `confuse.py`, `mist.py`, `nameless.py`,
`why.py`, `label.py`, `label_stats.py`, `pics.py`, `sign_diff.py`, `export_net.py`, `same_net.py`, `font_*.py`,
`fonts_split.py`, `sheet.py`, `sheet2.py`, `sheet_signs.py`, `show_cut.py`, `glyph*.py`, `train_glyphs.py`.

**Another program, and a small model for headings**

| Script | What it does |
|---|---|
| `other_tool.py`, `md_blocks.py`, `pmc_truth.py`, `score_pmc.py` | compare HTPD with PyMuPDF4LLM, both against the text of the publisher |
| `lines.py`, `train_lines.py`, `judge.py`, `judge2.py` | trial: a tiny model that finds headings. Not used, see `STATE.md` |

**The reader** (`ev/`)

| Script | What it does |
|---|---|
| `run_eval_b.py SYSTEM SPLIT FOLDER NAME` | runs the evaluation on the files of any folder and does not touch `eval/results`. `RR_WEIGHTS=FILE` takes other weights |
| `passage2.py`, `sem.py`, `embed.py` | trials: search line by line; search by meaning. Results: `results/reader-by-commit.md` |

**Getting the documents, and commits**

| Script | What it does |
|---|---|
| `fetch_lists.py LIST...` | downloads the documents of `lists/` again |
| `fetch_eval_pdfs.sh` | downloads the five manuals of the evaluation and checks them |
| `pmc_sample.py`, `pmc_more.py`, `wild_sample.py` | how the lists were made: at random, not picked by hand |
| `commit.sh MESSAGE_FILE PATH...` | commits only these paths, with the owner as author. The variable `TRAILERS` holds the last lines of the message |

The scripts that are not named here are small helpers for one question of one day.

**The programs in `dbg/`** are all built in the same way:

```bash
P=/home/user/htpd/third_party/pdfium; H=/home/user/htpd
g++ -std=c++23 -O2 -I$P/include -I$H/include -I$H/src dbg/codes.cpp $H/build/libhtpd_core.a -o dbg/codes -L$P/lib -lpdfium -Wl,-rpath,$P/lib
```

**The changes in `patches/`** (`patch -p1 < FILE` in a copy of the project at the commit that is named):

| File | For commit | What it does |
|---|---|---|
| `page-size.patch` | 0c04e59 | the right size of turned pages; waits for an answer, see "Questions for the owner" in `STATE.md` |
| `print-gaps.patch` | 39d7d42 | prints every space that was thrown away, for `gaps.sh` and `gap_label.py` (build it in `src-gap/`) |
| `print-spaces.patch` | 39d7d42 | the same with other numbers, for `spaces.sh` and `spaces.py` (build it in `src-sp/`) |

## Set up the work place again

Needed: Linux, `git`, g++ 13 or newer, `make`, Python 3.13, `pdftotext` (package `poppler-utils`), and `tesseract` for
OCR. Used here: Ubuntu 24.04 with 4 processors, no graphics card. All documents together take about 3.3 GB.

1. The project and the converter. `URL` is the address of this repository (the green button "Code" on GitHub shows it).

```bash
git clone URL /home/user/htpd
```
```bash
cd /home/user/htpd && git checkout claude/intelligent-euler-v8ycip && ./scripts/get_pdfium.sh && make && make test
```

2. This branch as the work folder. (At another place: make a link `/tmp/htpd-work` to it.)

```bash
git clone --single-branch --branch claude/work-files URL /tmp/htpd-work
```
```bash
cd /tmp/htpd-work && mkdir -p chk cg fonts/deb fonts/all data/signs-fonts && python3 -m venv venv && venv/bin/pip install -r lists/python-packages.txt
```

3. The documents. The first line gets everything that is in the lists; one name is enough for a start.

```bash
python3 scripts/fetch_lists.py pmc pmctrain pmcmore wild
```
```bash
bash scripts/fetch_eval_pdfs.sh
```
```bash
cd /home/user/htpd && python3 tests/bench/run_bench.py --fetch --set articles,articles-test
```

4. The fonts, only for the training of signs (Ubuntu 24.04):

```bash
cd /tmp/htpd-work/fonts/deb && sed 's/ /=/' ../../lists/font-packages.txt | xargs apt-get download && for f in *.deb; do dpkg-deb -x "$f" ../all; done
```

5. The training of signs. It downloads its own articles (`model/signs.list`) into `model/data/signs`. The trial tools
   use the same folder:

```bash
ln -s /home/user/htpd/model/data/signs /tmp/htpd-work/data/signs
```
```bash
cd /home/user/htpd && make build/cut_signs && /tmp/htpd-work/venv/bin/python -m model.train_signs --fonts /tmp/htpd-work/fonts/all
```

6. For `speed.sh`: the 100 articles as folders.

```bash
cd /tmp/htpd-work && for p in /home/user/htpd/build/articles/dev/*.pdf; do n=$(basename "$p" .pdf); mkdir -p "cmp/dev/$n"; ln -sf "$p" "cmp/dev/$n/a.pdf"; ln -sf "${p%.pdf}.xml" "cmp/dev/$n/a.xml"; done
```

7. For `asan_dir.sh`: a copy of the project, built so that it reports memory errors.

```bash
mkdir -p /tmp/htpd-work/src-asan && cd /home/user/htpd && cp -r Makefile include src cli tests /tmp/htpd-work/src-asan/
```
```bash
cd /tmp/htpd-work/src-asan && make -j4 all build/htpd_tests PDFIUM_ROOT=/home/user/htpd/third_party/pdfium OPT="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" LDFLAGS="-fsanitize=address,undefined -L/home/user/htpd/third_party/pdfium/lib -Wl,-rpath,'\$\$ORIGIN'"
```

8. For the trials in `ev/`: the files of the evaluation (`eval/README.md` of the project says how), and for search by
   meaning a small language model of 83 MB:

```bash
mkdir -p /tmp/htpd-work/minilm && curl -sS https://chroma-onnx-models.s3.amazonaws.com/all-MiniLM-L6-v2/onnx.tar.gz | tar xz -C /tmp/htpd-work/minilm
```

## The lists

| List | Documents | Used for |
|---|---:|---|
| `lists/pmctrain.txt` | 340 | articles that may be looked at. 100 of them are the part `articles` of the bench |
| `lists/pmc.txt` | 110 | articles that must only be **counted**. 65 of them are the part `articles-test` of the bench |
| `lists/pmcmore.txt` | 920 | more articles with a free licence, for the training of signs (not in `pmc` or `pmctrain`) |
| `lists/wild.txt` | 96 | PDFs from the web. The first four digits are the zip of the public collection CC-MAIN-2021-31 |

**Please keep to it:** nobody looks into the articles of `pmc.txt` to improve something. After that the numbers would not
be honest any more.
