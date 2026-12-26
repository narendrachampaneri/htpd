# Working on HTPD

How the project is laid out and how a change is checked. The rules stand in
[`AGENTS.md`](../AGENTS.md), how to send a change in [`CONTRIBUTING.md`](../CONTRIBUTING.md).

## The folders

```
include/ src/ cli/   the program htpd (C++23; PDFium is used in one file only)
reader/              the reader in Python: search, answer, MCP server, no dependencies
skills/              the skills for AI apps and for the Claude Code plugin
.claude-plugin/      the Claude Code plugin and its marketplace (this repository is both)
model/               the networks: how they are trained, their model cards
eval/                questions, harness and report for the reader
tests/               C++ tests, small test PDFs, the benchmark, the document zoo, the stress test
docs/                the documents
examples/            one PDF in every form that HTPD writes
scripts/             get PDFium, build the skill, make the Unicode tables
```

There are two builds. The Makefile finds `src/*.cpp` by itself; a new source file must also be
added to `CMakeLists.txt`.

## The check of a change to the converter

Four limits, measured before and after the change on the same machine:

1. **Accuracy is never worse** on any measure, for any PDF of the public benchmark: text, pages,
   headings, tables, reading order, figures.
2. **Time**: the whole benchmark at most 10 % slower.
3. **Size**: files at most 5 % larger.
4. **Clean**: all tests pass, both builds (make, CMake) give no warning, and one run under
   AddressSanitizer and UBSan over the public benchmark finds nothing.

A feature that costs more than this can be an option that is off by default. A feature without a
gain that can be measured is not kept.

```sh
# 1. once, at the start
./scripts/get_pdfium.sh
make -j"$(nproc)" && make test
mkdir -p build/before && cp build/htpd build/libpdfium.so build/before/
python3 tests/bench/run_bench.py --fetch --set public --tag before

# 2. while working: the tests, and which documents change at all
make test
python3 tests/bench/same_output.py --a build/before/htpd --set public

# 3. at the end
make test && python3 -m pytest && python3 tests/bench/test_bench.py
python3 tests/bench/run_bench.py --set public --tag after
python3 tests/bench/run_bench.py --compare build/bench/before.json build/bench/after.json
```

A document whose file did not change needs no further check. For the documents that changed:

- **Reader**, when a manual of the evaluation changed: `PYTHONPATH=reader:. python3 -m eval run
  htpd-rerank`, with `--split tune` while working and `--split test` once at the end.
- **Document zoo**, when one of its documents changed: `PYTHONPATH=reader python3
  tests/zoo/run_zoo.py build/zoo`.
- **Stress test**, once at the end: `tests/stress/run.py`.

[`tests/bench/README.md`](../tests/bench/README.md) explains every number.

## A release

The maintainer publishes releases.

1. **Version.** The version of the program stands in `include/htpd/types.hpp`, `CMakeLists.txt` and
   `skills/convert/scripts/convert.sh`; that of the reader in `pyproject.toml`, `reader/htpd_reader/__init__.py`,
   `.claude-plugin/plugin.json` and `server.json`. `CHANGELOG.md` gets a heading for the release.
2. **Packages.** Push this as a pull request. `.github/workflows/package.yml` builds the program for x64 and Arm on an
   old Linux, tries it on others, and shows the SHA-256 of both packages ("Pack"). Put them into `convert.sh`: the
   Claude Code plugin downloads only these. The old Linux is named by its digest in `package.yml`; when it is some
   months old, take the newest one first (`docker pull quay.io/pypa/manylinux_2_28_x86_64` shows it).
3. **Publish.** Merge, and publish a release on GitHub with the tag `v<version>`. `package.yml` builds the packages
   again - the same program gives the same package, byte for byte - and puts them and `htpd-skill.zip` on the release
   page. That takes about a quarter of an hour. `publish.yml` puts the reader on PyPI and lists its MCP server.
