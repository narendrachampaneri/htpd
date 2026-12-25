"""Writes clean/pr.md: the text of the pull request, with the tables as they stand in the files."""
import re, sys
from pathlib import Path
R = Path('/tmp/claude-0/s/757132536798/scratchpad/wt-clean')
readme, bench = (R/'README.md').read_text(), (R/'tests/bench/README.md').read_text()
def between(text, a, b): return text.split(a)[1].split(b)[0].strip()
search = between(readme, '<!-- numbers, short: hidden test, answer in the text -->', '<!-- numbers: end -->')
claude = between(readme, '<!-- made by tests/bench/claude_test.py: begin -->', '<!-- made by tests/bench/claude_test.py: end -->')
tools = between(readme, '<!-- made by tests/bench/compare_tools.py: begin -->', '<!-- made by tests/bench/compare_tools.py: end -->')
rows = [[c.strip() for c in l.strip('|').split('|')] for l in bench.split('| `articles-test` (65)')[1].split('\n\n')[0].splitlines()[2:]]
names = ['Headings found', 'False headings (fewer is better)', 'Paragraphs whole, in a block of their own', 'Table cells in the right row', 'Tables with 90 % of their cells right', 'Special signs found (±, μ, ≤, Greek letters)']
change = '\n'.join(['| | `main` | this branch |', '|---|---:|---:|', *(f'| {n} | {a} | **{b}** |' for n, a, b in zip(names, rows[0][1:], rows[-1][1:], strict=True))])
cpp, python = sys.argv[1:3]
text = f"""## What is better now

HTPD answers in one step now: `htpd ask manual.pdf "How hot may it get?"` gives the few passages of a PDF that answer, word for word, with their pages. A small neural network inside the program finds them, also when the question uses other words than the document. No Python, no graphics card, no internet.

* **`htpd ask` and `htpd mcp`**: for every AI chat, and for every program that speaks the Model Context Protocol. The Claude Code plugin uses them, too.
* **`htpd convert --md`**: the whole document as one small Markdown file with page marks.
* **The converter reads real documents better**: headings, tables, reading order, signs with a wrong code (`±` stored as `6`), hidden text, broken words, tagged PDFs.
* **For everybody who comes here**: a new front page, shorter documents, packages for older Linux systems and for Arm, benchmarks with known answers.

`CHANGELOG.md` has the whole list. There is no release and no version change in this pull request.

## How it was measured

**Finding the answer.** 538 questions about 40 documents that the network never saw. How often do the words that answer stand in the text that the AI gets? (`model/search/README.md`)

{search}

**What it saves.** One manual, 20 questions, answered by Claude. (`docs/BENCHMARK.md`)

{claude}

**Reading the PDF.** 65 articles that are only measured, never looked into. (`tests/bench/README.md`)

{change}

{'**Beside other free tools**, on the same articles (`docs/BENCHMARK.md`):' + chr(10) + chr(10) + tools + chr(10) if tools else ''}
## Check

- [x] `make test` and the Python tests pass, the build gives no warning ({cpp} C++ tests, {python} Python tests; `main` has 188 and 214)
- [x] Every new rule has a test that fails without it
- [x] `docs/FORMAT.md` is up to date: sections 3, 4 and 7 (title, tables, signs, joined lines, hidden text) and the new section 12 (`--md`). Files made earlier can still be read. To get the better text, convert the PDF again
- [x] No private documents, no text of documents that may not be published

One old test expects something else now, and the owner agreed: `reader_gives_the_size_of_a_rotated_page_as_shown` had the wrong page size. The evaluation question `debug-052` was brought up to date in the same way. All other old tests are as they were.

## Good to know

* **A release should follow the merge soon.** The front page describes `htpd ask`, and the newest release (0.1.2) does not have it. `docs/DEVELOPMENT.md` has the steps.
* `model/htpd-search.bin` (28 MB) and `src/signs_net.cpp` hold the numbers of the networks. Programs in `model/` write them; they need no reading.
* An AI wrote the questions for the training and for the hidden test, and no person has checked them all. The model card says so.
* "Create a merge commit" keeps the small commits, one topic each.

🤖 Generated with [Claude Code](https://claude.com/claude-code)

https://claude.ai/code/session_017tkX24MHyp7VgvMfNQgvh4
"""
Path('clean/pr.md').write_text(re.sub(r'\n{3,}', '\n\n', text)); print(text)
