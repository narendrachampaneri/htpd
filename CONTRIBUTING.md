# Contributing to HTPD

Thank you for your help. The most useful thing you can give is **a public PDF
that comes out wrong**: open an issue with a link to the PDF, the page, what the
file says and what it should say.

## Set up

Linux (or Windows with WSL), g++ 13 or newer, make, Python 3.10 or newer.

```sh
git clone https://github.com/narendrachampaneri/htpd.git && cd htpd
./scripts/get_pdfium.sh        # the PDF engine, once (about 4 MB)
make                           # builds build/htpd
make test                      # the C++ tests
python3 -m pytest              # the Python tests
```

## The rules

[`AGENTS.md`](AGENTS.md) holds all of them, for people and for coding agents. The
ones that matter most:

1. **Never lose text and never make text up.** When a case is not certain, the text
   stays as it stands in the PDF.
2. **Every new rule in the code has a test** that fails without the rule.
3. **All tests pass before a change is merged**, and neither build (make, CMake) gives
   a warning.
4. **The file format is a contract.** A change to what is written updates
   [`docs/FORMAT.md`](docs/FORMAT.md) in the same commit.
5. **Numbers are measured, never typed by hand**, and never on documents that were used
   for tuning or training.
6. **No new library.** The converter needs PDFium only, the reader needs only Python.
   Code from other projects only under MIT, BSD or Apache-2.0, named in [`NOTICE`](NOTICE).
7. **No private documents** in issues, tests or commits. Rebuild the case as a small
   PDF of your own (`tests/data/make_test_pdfs.py` shows how).

## A pull request

- One topic, small commits, a title that says what is better now.
- Say what you measured. For the converter: `tests/bench/run_bench.py` before and after
  ([how](tests/bench/README.md)).
- By sending it you agree that your work is published under the
  [Apache License 2.0](LICENSE).

[`docs/README.md`](docs/README.md) lists all documents;
[`docs/ROADMAP.md`](docs/ROADMAP.md) says what is planned.
