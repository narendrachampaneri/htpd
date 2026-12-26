# htpd-reader

Reads HTPD files with Python, and finds the exact lines that answer a question, with their pages. Only the standard
library, no download of a model, no graphics card.

An HTPD file is a PDF made ready for AI: its exact text with the page of every paragraph, its headings, tables as rows
and its figures. The free program [HTPD](https://github.com/narendrachampaneri/htpd) makes it:
`htpd convert manual.pdf --single`.

**Do you only want to ask a PDF?** Then take the program itself. `htpd ask manual.pdf "How hot may it get?"` needs no
Python, and its neural network finds more answers than this package. This package is for your own Python code and for
systems without the program.

## Install

```sh
pip install htpd-reader
```

Python 3.10 or newer. `pip install "htpd-reader[yaml]"` adds PyYAML, which reads the fields a little faster.

## Command line

```sh
htpd-read ask      manual.htpd "What is the maximum NPU frequency?" [--context]
htpd-read contents manual.htpd [--depth 2]            # the tree of sections with pages
htpd-read section  manual.htpd 3.1                    # one section: its number, its label or its ID
htpd-read search   manual.htpd temperature exceeds    # the sections that hold all the words
htpd-read figure   manual.htpd F12 -o F12.png         # the picture of a figure
htpd-read check    manual.htpd [--pdf manual.pdf]     # lists every problem of the file
```

`ask` prints the exact lines of the file: a row of a table with the row that names its columns, a sentence, a line of
code, each with its page and section. `--context` adds the sections they come from. When the file cannot answer, it
prints `Not found in this file.` and why, for example `(the file never mentions HDMI)`.

`--json` gives every result as data. `check` ends with exit code 1 when there is an error.

## Library

```python
from htpd_reader import open_bundle, check

b = open_bundle("manual.htpd")         # one file or a folder
s = b.find("2.1.1")                    # by number, ID or file name
for block in s.blocks:                 # kind: paragraph, table, code or figure
    print(block.page, block.kind, block.text)
print(b.ancestors(s), b.next(s), b.children(s))
print(check(b))                        # [] for a good file
```

The text of a block is byte for byte the text of the file. The only change: a backslash at the very start of a
paragraph is not part of the text
([format, section 4.3](https://github.com/narendrachampaneri/htpd/blob/main/docs/FORMAT.md)).

## Server for AI programs (MCP)

```json
{
  "mcpServers": {
    "htpd": { "command": "uvx", "args": ["htpd-reader", "--bundles", "/path/to/folder"] }
  }
}
```

It reads the `.htpd` files of that folder and has the tools `list_bundles`, `contents`, `search`, `open_section`, `ask`,
`figure` and `check`. The program has a server of its own, `htpd mcp`, that also takes PDFs.

## More

* [How the reader finds an answer, and how it is measured](https://github.com/narendrachampaneri/htpd/blob/main/docs/READER.md)
* [HTPD on GitHub](https://github.com/narendrachampaneri/htpd): the program, the format, the tests
* [Questions and errors](https://github.com/narendrachampaneri/htpd/issues)

Apache License 2.0.

<!-- mcp-name: io.github.narendrachampaneri/htpd -->
