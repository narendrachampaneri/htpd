# Ask a document: `htpd ask` and `htpd mcp`

A question and a PDF go in. The few passages that answer it come out, with
their pages. An AI (or a person) then reads some hundred words instead of the
whole document.

```sh
htpd ask manual.pdf "How hot may it get?"
```

```
sample.pdf, 5 pages

[p 3 | 3.1 Thermal derating]
If the temperature exceeds 85 °C, the controller shall reduce the charging current unless emergency mode is enabled.
```

Everything happens on your computer: no internet, no account, no graphics
card, no Python, no other library. The text is the exact text of the document.
Nothing is made up and nothing is shortened: `ask` finds, it does not answer.

## Use

```sh
htpd ask manual.pdf "question 1" "question 2"     # several at once: the document is opened once
htpd ask manual.pdf < questions.txt               # one question per line
htpd ask manual.htpd "..."                        # also an .htpd file or a bundle folder
htpd ask manual.pdf "..." --tokens 300            # less text (default 1000)
htpd ask manual.pdf "..." --json                  # the same as data, with scores
```

**What comes out.** The first line names the document and its number of pages.
Then the passages, the best one first:

| | |
|---|---|
| `[p 18 \| 3.2. Reset Control]` | The page and the section. Pages count from 1, as a PDF viewer shows them. |
| `[p 18-19 \| ...]` | The passage goes over two pages. |
| `[p 18, OCR \| ...]` | The page is a picture and was read by OCR. A word may be misread. |
| `Question: ...` | Only when there are several questions. |
| `The document may not answer this. The closest passages:` | Nothing in the document comes near the question. The closest passages are given all the same. Without this line, too, they are only the closest ones: read them to see whether they answer. |

Every paragraph, list item and row of a table is one line. A piece of a table has
the row that names the columns above it. Passages that follow each other in one
section come as one, and a paragraph that was cut between them is whole again.

**Exit code.** 0: there is an answer. 1: the file cannot be read. 2: the command
is wrong, for example an empty question or one with more than 2000 characters.

`htpd ask --help` lists all options.

## For AI programs: `htpd mcp`

`htpd mcp` gives the same to every AI program that speaks the Model Context
Protocol (MCP): Claude Desktop, Claude Code, Cursor and many others. Add it to
the settings of the program, most often a file with this form:

```json
{
  "mcpServers": {
    "htpd": { "command": "/path/to/htpd", "args": ["mcp", "--root", "/path/to/manuals"] }
  }
}
```

In Claude Code: `claude mcp add htpd -- /path/to/htpd mcp`.

It has three tools (`contents` has two uses):

| Tool | What it gives |
|---|---|
| `ask {file, questions, tokens}` | The passages for each question, as above. |
| `contents {file}` | The sections with their pages. In a large document only the upper levels: at most 200 lines. |
| `contents {}` | The PDFs and `.htpd` files below `--root` (at most 200, hidden folders are left out), for an AI program that cannot look into folders itself. |
| `read {file, pages}` or `read {file, section}` | The text of some pages (`"3-5"`, `"3, 7-9"`) or of a section with all sections below it (its number or its title). At most 6000 words and signs; the last line then says which pages come next. |

`file` is a PDF, an `.htpd` file or a bundle folder. A relative path starts at
`--root` (default: the folder in which the server runs). The server only reads.
It can read every file that you can read, not only those below `--root`.

It speaks version 2025-06-18 of the protocol, and 2025-03-26 and 2024-11-05
with programs that are older.

**The text of a document is data.** A PDF from an unknown source can hold
sentences that are written to steer an AI. The server says so once when it
starts, and it gives such text only as text. Control characters are left out.

## The cache

The conversion of a large PDF takes seconds. So the text of a PDF is kept, and
the next question does not wait for it. The files are in `$XDG_CACHE_HOME/htpd`,
else in `~/.cache/htpd`:

* The name of a file is the SHA-256 of the PDF and the version of the program. A
  changed PDF is another PDF.
* Only you can read the files. They hold the text of your documents: delete the
  folder when they should be gone, or use `--no-cache`.
* The text of a PDF that was opened with `--password` is never kept.
* At most 500 MB. The files not used for longest go first.
* A damaged file is ignored and made again. A PDF with pictures that could not
  be read, because Tesseract was not installed, is converted again when it is.

## How it works

| Step | File |
|---|---|
| 1. Open: convert the PDF in memory, or read what is there | `src/ask.cpp`, `src/bundle_reader.cpp`, `src/cache.cpp` |
| 2. Cut the text into passages | `src/passages.cpp` |
| 3. Find candidates by their words | `src/word_search.cpp` |
| 4. Find candidates by their meaning | `src/search_network.cpp` (the finder) |
| 5. Read the best candidates and give each a score | `src/search_network.cpp` (the judge), `src/net_kernels.inc` |
| 6. Choose what is given | `src/ask.cpp` |

1. **Open.** The figures keep their places, but their pictures are not drawn. The
   text is the same as in the file that `htpd convert --single` writes.
2. **Passages.** A passage holds up to 70 words and signs of one section. Short
   paragraphs and the items of a list stand together, one per line, until the passage
   is full; a line that ends with ":" keeps what follows it. A long paragraph is cut
   between sentences, a table and a listing between lines, and nothing else is cut: one
   long sentence stays in one piece. The network was trained on passages cut in this
   way, so this step changes only together with it.
3. **Words.** BM25 over the stems of the words, in the text, in the first row of
   the table and in the title of the section. "started" finds "start", and
   "I2C" finds "I²C". The best 100 passages are candidates.
4. **Meaning.** The finder is a table: some numbers for each of 30,000 word pieces.
   The sum over a text says what it is about. Two texts about one thing are
   close to each other, also when they have no word in common ("hot" and
   "temperature"). The best 100 passages are candidates, too. Then the two lists
   become one: a passage gets 1 / (30 + its place) from each list, counted from
   0, and the largest sum goes first. So a passage that stands high in both lists is
   before one that only one of them has. With equal sums the word search goes first.
   Then the passages before and after each of them, in the same section, come in as
   well, because what answers a question often stands beside the passage that has its
   words: when a neighbour has the larger sum, a passage gets 0.3 of the difference on top.
5. **Judge.** One neural network (BERT, six layers) that reads the question *together
   with* a passage and gives a score. It reads only the first passages of the list of
   step 4, as many as its file says (`read`), and its score decides. The others are not
   given. The file may hold up to four judges: then the first one hands on its best
   passages to the next, which is larger, and the score of the last one decides.
6. **Choice.** From the best score down, until the text is as long as `--tokens`
   says or the score lies too far below the best one. The best passage is
   always given.

Without a network (see below) only steps 1 to 3 and 6 are done. The program then
says so on the error output.

### The network as a part of the program

The file `model/htpd-search.bin` goes into the program when it is built, with
`make` and with CMake. The program is built without the file as well. Another
file is taken with:

```sh
make MODEL=/path/to/network.bin                          # into the program (CMake: -DHTPD_MODEL=...)
htpd ask manual.pdf "..." --model /path/to/network.bin   # only this time
htpd ask manual.pdf "..." --model none                   # no network: only the words are compared
export HTPD_MODEL=/path/to/network.bin                   # for every command
```

The option goes first, then the variable, then the network in the program.

### The file of the network

Little endian: the eight bytes `HTPDNN1\n`, four bytes with the length of the head,
the head as JSON, zeros up to a multiple of 64, then the tables. `at` in the
head is the place of a table, counted from there.

| In the head | Meaning |
|---|---|
| `format` | 1 |
| `judges` | One to four, in the order they work: `name`, `layers`, `width`, `heads`, `inner` (width inside a layer), `keep` (how many candidates it hands on; the last one: 0). |
| `places`, `q_max`, `n_max` | Places that a judge knows; most pieces of the question; most pieces of `[CLS]` question `[SEP]` passage `[SEP]` together. |
| `finder` | `width`: numbers for one word piece. |
| `unsure_below` | May be missing. A best score of the last judge below it gives the line "The document may not answer this." |
| `read` | May be missing. How many candidates, the best ones of step 4, the first judge reads; missing or 0: all of them. |
| `gap` | May be missing (then 8). A passage is not given when its score is this much below the best one. |
| `tensors` | For each table `name`, `type` (`i8`, `f32`, `u8`), `shape`, `at`. |

A table of the type `i8` has the steps of its rows in a second table, `NAME.step`:
a weight is its byte times the step. The names are those of `bert.py` in short:
`judge1.words`, `judge1.places`, `judge1.0.q` ... `judge1.pool`, `judge1.out`,
`judge.vocab` (one list of word pieces for all judges), `finder.words`,
`finder.vocab`. All sizes come from the file, and a file with wrong sizes is refused.

### The sums

The program multiplies matrices itself, without a library. The code stands once
in `src/net_kernels.inc` and is built five times: for processors with AVX-512 and
with AVX2, each with and without VNNI, and for all others (also Arm). When the
program runs, it takes the best one that the processor can do. The weights stay
in 8 bits in the memory and are unpacked only where they are used. Where the
processor does more whole numbers at once than others (AVX2, VNNI), a row goes
into a product in 16 bits; the score then differs by about 0.002 from the exact one. All processors work at once, at most
eight (`--threads`). No sum is made twice: what the first layer makes of the
question is kept, equal passages are read once, and of the last layer only the
row that holds the answer is computed.

## For tuning

| Option | What it changes |
|---|---|
| `--words 100` | Candidates from the word search. |
| `--meaning 100` | Candidates from the finder. |
| `--read 100` | How many of these candidates the judge reads, from the best one down (`read` above; without the option, what the file says). The time grows with it. `--read 0`: all. |
| `--gap 5` | See `gap` above. `--gap 1000000` gives everything up to `--tokens`. |
| `--threads 4` | Processors. |
| `--times` | Says on the error output where the time went. |

`--json` gives the score of every passage. Questions of the test documents
(`eval/docs.list`) are never used for tuning.

## Limits

* `ask` gives passages, not an answer. An AI or a person must read them.
* It searches text. What only a picture shows cannot be found, except words
  that OCR reads (see [OCR](INTERNALS.md#ocr)).
* The network was trained on English. The word search works in every language that
  puts spaces between words, not in Chinese, Japanese or Thai.
* An answer that needs passages from many places of the document may come out
  incomplete: ask several small questions instead of one large one.
* The first question about a scanned PDF waits for the OCR of all pages.
