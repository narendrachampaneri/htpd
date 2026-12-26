**Ask a PDF. Get the lines that answer, word for word, with their pages. Give them to any AI.**

One program for your own computer: no account, no cloud, no Python, no graphics card.

```sh
curl -L https://github.com/narendrachampaneri/htpd/releases/latest/download/htpd-linux-x64.tar.gz | tar xz
./htpd-linux-x64/htpd ask manual.pdf "How hot may it get?"
```

## New

- **`htpd ask`**: a PDF and a question go in, the few passages that answer come out. A small neural network inside the program finds them, also when the question uses other words than the document. One question about a manual of 119 pages costs Claude 1,691 tokens in place of 100,296, with the same right answers (20 of 20).
- **`htpd mcp`**: the same for every AI program that speaks the Model Context Protocol: Claude, Cursor, VS Code, Gemini CLI, Codex.
- **`htpd convert --md`**: the whole document as one small Markdown file for any AI chat.
- **Better text from real documents**: headings, tables, columns, special signs (`±`, `μ`, `≤`), words broken at the end of a line. On 65 scientific articles it was measured beside six other free tools: [the numbers](https://github.com/narendrachampaneri/htpd/blob/main/docs/BENCHMARK.md).
- **The Claude Code plugin** answers a question about a PDF in one step: `/plugin marketplace add narendrachampaneri/htpd`, then `/plugin install htpd@htpd`.

The whole list: [CHANGELOG](https://github.com/narendrachampaneri/htpd/blob/main/CHANGELOG.md).

## Downloads

| File | For |
|---|---|
| `htpd-linux-x64.tar.gz` | Linux from 2019 on, and Windows with WSL |
| `htpd-linux-arm64.tar.gz` | The same for Arm |
| `htpd-skill.zip` | AI apps that run small Python scripts, but no program of your computer |

`pip install htpd-reader` gets the reader for Python.

## Good to know

- The network was trained on English. In other languages the word search does most of the work.
- Files made with an older version can still be read. To get the better text, convert the PDF again.
- To read scanned pages: `sudo apt install tesseract-ocr`.
- Programs for Windows and macOS are planned.
