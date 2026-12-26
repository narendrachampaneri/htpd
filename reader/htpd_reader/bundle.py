"""Read an HTPD bundle exactly as docs/FORMAT.md describes it.

Nothing here changes text. The only rule applied to the text of a bundle is
the one of FORMAT.md section 4.3: a backslash at the very start of a
paragraph is not part of the text.

A bundle that breaks the format is still opened as far as possible. What is
wrong is collected in `Bundle.problems`; `check.py` adds the checks that need
the whole bundle.
"""

from __future__ import annotations

import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Iterator

import os

from . import miniyaml

# PyYAML when it is installed (the C loader is much faster on large bundles);
# otherwise the small reader of the fields HTPD writes, so that the reader
# also runs with nothing but Python (an AI chat's sandbox, for example).
# HTPD_NO_YAML=1 forces the small reader (for its tests).
try:
    if os.environ.get("HTPD_NO_YAML"):
        raise ImportError
    import yaml

    _Loader: Any = getattr(yaml, "CSafeLoader", yaml.SafeLoader)
    _FieldError: tuple[type[Exception], ...] = (yaml.YAMLError, miniyaml.MiniYAMLError)
except ImportError:
    yaml = None
    _Loader = None
    _FieldError = (miniyaml.MiniYAMLError,)


def load_fields(text: str) -> Any:
    """The fields at the top of a file, as Python values."""
    if yaml is not None:
        return yaml.load(text, Loader=_Loader)
    return miniyaml.load(text)


def _field_error_line(e: Exception) -> int | None:
    mark = getattr(e, "problem_mark", None)
    if mark is not None:
        return mark.line + 2
    line = getattr(e, "line", None)
    return line + 1 if isinstance(line, int) else None

FORMAT_VERSIONS = ("0.1",)
DOCUMENT_ID = "document"
PARTS = ("# Location", "# Text", "# Links", "# Subsections", "# Neighbours")
NO_TEXT_LINE = "_No text directly under this heading._"

_PAGE_MARK = re.compile(r"^<!-- page ([0-9]+) -->$")
_FIGURE_MARK = re.compile(r"^<!-- figure (F[0-9]+) -->$")
_FIGURE_IMAGE = re.compile(r"^!\[(F[0-9]+): ((?:[^\]\\]|\\.)*)\]\(([^)\s]+)\)$")
FIGURES_PART = "# Figures"  # the pictures at the end of a single file
_FIGURE_DATA = re.compile(r"^<!-- htpd figure (\{.*\}) -->$")
_FENCE_OPEN = re.compile(r"^(`{3,})(.*)$")
# A Markdown link outside of the text of the PDF: [label](target)
_LINK = re.compile(r"\[(?:[^\]\\]|\\.)*\]\(([^)\s]+)\)")


class BundleError(Exception):
    """The folder cannot be read as a bundle at all (no document.md)."""


@dataclass(frozen=True)
class Problem:
    """One thing that is wrong with a bundle."""

    severity: str  # "error" or "warning"
    code: str  # short, stable name, e.g. "parent-child-mismatch"
    file: str  # path inside the bundle, e.g. "sections/0003-1-introduction.md"
    message: str
    line: int | None = None

    def to_dict(self) -> dict[str, Any]:
        return {
            "severity": self.severity,
            "code": self.code,
            "file": self.file,
            "line": self.line,
            "message": self.message,
        }

    def __str__(self) -> str:
        where = self.file if self.line is None else f"{self.file}:{self.line}"
        return f"{self.severity}: {where}: {self.message} [{self.code}]"


_MERGED = re.compile(r"\s*(?:\[(>+)\])?\s*(?:\[(=+)\])?$")


def cell_span(cell: str) -> tuple[str, int, int]:
    """(text of a cell without its marks, columns it covers to the right, rows it covers below).

    FORMAT.md 4.6: "Rates [>]" goes over one more column, "Name [=]" over one more row."""
    m = _MERGED.search(cell)
    if m is None or not (m.group(1) or m.group(2)):
        return cell, 0, 0
    return cell[: m.start()], len(m.group(1) or ""), len(m.group(2) or "")


@dataclass(frozen=True)
class TableRow:
    """One row of a table block, read the way FORMAT.md 4.2 and 4.6 define it."""

    text: str  # the exact line of the file
    page: int | None  # its page: a joined table goes on over pages
    over: str = ""  # the cells of rows above that reach into this row; the file writes them once, where they start
    is_header: bool = False  # it names the columns


@dataclass(frozen=True)
class Block:
    """One piece of the text of a section.

    kind:  "paragraph", "table" (rows with " | " between cells), "code"
           (monospace text, line by line) or "figure" (FORMAT.md 4.5).
    text:  the exact text. For a paragraph, after the backslash rule. For a
           figure, the words of its image line (its caption) as written.
    page:  page number (from 1) of the nearest page mark above, or None when
           the block stands before the first page mark (a format error).
    line:  line of the file where the block starts (from 1).
    """

    kind: str
    text: str
    page: int | None
    line: int
    figure: str | None = None  # "F12" for a figure block
    target: str | None = None  # where its picture is: "../figures/F0012.png" or "#F12"

    def rows(self) -> list[list[str]]:
        """The cells of a table block. Empty cells are kept as "". The page
        marks inside a joined table are no rows."""
        return [row.text.split(" | ") for row in self.table_rows()]

    def table_rows(self) -> list[TableRow]:
        """The rows of a table block, each with its page and the merged cells that reach into it."""
        if self.kind != "table":
            raise ValueError("only a table block has rows")
        lines: list[tuple[str, int | None]] = []
        page = self.page
        for line in self.text.split("\n"):
            mark = _PAGE_MARK.match(line)
            if mark:
                page = int(mark.group(1))
            else:
                lines.append((line, page))
        cells = [[cell_span(c) for c in line.split(" | ")] for line, _ in lines]
        over: list[list[str]] = [[] for _ in lines]
        for i, row in enumerate(cells):
            for text, _, down in row:
                for below in over[i + 1 : i + 1 + down] if text else ():
                    below.append(text)
        names = _header_rows(cells)
        return [TableRow(line, pg, " | ".join(over[i]), i < names) for i, (line, pg) in enumerate(lines)]

    @property
    def words(self) -> str:
        """The text without the page marks inside a joined table."""
        if self.kind != "table" or "<!-- page " not in self.text:
            return self.text
        return "\n".join(line for line in self.text.split("\n") if not _PAGE_MARK.match(line))

    @property
    def pages(self) -> list[int]:
        """The pages of the block: more than one only for a joined table."""
        if self.page is None:
            return []
        if self.kind != "table" or "<!-- page " not in self.text:
            return [self.page]
        return [self.page] + [int(m.group(1)) for m in map(_PAGE_MARK.match, self.text.split("\n")) if m]

    @property
    def caption(self) -> str:
        """The caption of a figure, without the escapes of a Markdown link."""
        return re.sub(r"\\(.)", r"\1", self.text)

    def to_dict(self) -> dict[str, Any]:
        d = {"kind": self.kind, "page": self.page, "line": self.line, "text": self.text}
        if self.figure:
            d["figure"] = self.figure
        return d


def _header_rows(cells: list[list[tuple[str, int, int]]]) -> int:
    """How many rows at the top name the columns. One; more when a cell of the
    first row goes over several columns: their own names stand below it."""
    if len(cells) < 2:
        return 0
    wide = [(j, right) for j, (text, right, _) in enumerate(cells[0]) if text and right]
    if not wide or not any(sum(1 for c in cells[1][j : j + right + 1] if c[0]) > 1 for j, right in wide):
        return 1
    names = 1 + max(1, max(down for _, _, down in cells[0]))
    return names if names < len(cells) else 1


@dataclass
class Ref:
    """A link of the PDF from the text of a section to another section (FORMAT.md 4.4)."""

    text: str  # the words of the link, as on the page ("" when it has none)
    target: str  # ID of the section it leads to
    page: int | None  # page of the place it leads to

    def to_dict(self) -> dict[str, Any]:
        return {"text": self.text, "target": self.target, "page": self.page}


@dataclass
class Node:
    """The document or one section, with its fields and its body."""

    id: str
    path: str  # path inside the bundle, e.g. "sections/0008-2-1-1-limits.md"
    fields: dict[str, Any]  # everything between the two lines of ---
    location: str = ""  # the path line of # Location ("" for the document)
    blocks: list[Block] = field(default_factory=list)
    links: list[tuple[int, str]] = field(default_factory=list)  # (line, target) outside # Text
    body: str = ""
    refs: list[Ref] = field(default_factory=list)  # links of the PDF to other sections

    # --- the fields, read the way FORMAT.md defines them ---

    @property
    def htpd(self) -> dict[str, Any]:
        value = self.fields.get("htpd")
        return value if isinstance(value, dict) else {}

    @property
    def kind(self) -> str:
        return str(self.htpd.get("node", ""))

    @property
    def title(self) -> str:
        return str(self.fields.get("title", ""))

    @property
    def description(self) -> str:
        return str(self.fields.get("description", ""))

    @property
    def number(self) -> str | None:
        value = self.htpd.get("number")
        return None if value is None else str(value)

    @property
    def order(self) -> int | None:
        return _int_or_none(self.htpd.get("order"))

    @property
    def level(self) -> int | None:
        return _int_or_none(self.htpd.get("level"))

    @property
    def heading_from(self) -> str | None:
        value = self.htpd.get("heading_from")
        return None if value is None else str(value)

    @property
    def page_start(self) -> int | None:
        return _int_or_none(self.htpd.get("page_start"))

    @property
    def page_end(self) -> int | None:
        return _int_or_none(self.htpd.get("page_end"))

    @property
    def span_page_end(self) -> int | None:
        return _int_or_none(self.htpd.get("span_page_end"))

    @property
    def parent(self) -> str | None:
        value = self.htpd.get("parent")
        return None if value is None else str(value)

    @property
    def children(self) -> list[str]:
        value = self.htpd.get("children")
        return [str(c) for c in value] if isinstance(value, list) else []

    @property
    def previous(self) -> str | None:
        value = self.htpd.get("previous")
        return None if value is None else str(value)

    @property
    def next(self) -> str | None:
        value = self.htpd.get("next")
        return None if value is None else str(value)

    @property
    def ocr_pages(self) -> list[int]:
        """Pages of this section whose text was read from pictures by OCR (it may hold misread words)."""
        value = self.htpd.get("ocr_pages")
        return [p for p in value if isinstance(p, int)] if isinstance(value, list) else []

    @property
    def pages(self) -> list[int]:
        """The pages that hold text of this node, in order, without repeats."""
        seen: list[int] = []
        for b in self.blocks:
            seen += [p for p in b.pages if p not in seen]
        return seen

    @property
    def text(self) -> str:
        """All blocks of text, one empty line between them. Exact text, no page
        marks. A figure is no text (its caption stands in the text as well)."""
        return "\n\n".join(b.words for b in self.blocks if b.kind != "figure")

    @property
    def figures(self) -> list[Block]:
        return [b for b in self.blocks if b.kind == "figure"]

    def summary(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "title": self.title,
            "number": self.number,
            "level": self.level,
            "order": self.order,
            "page_start": self.page_start,
            "page_end": self.page_end,
            "span_page_end": self.span_page_end,
            "parent": self.parent,
            "children": self.children,
            "previous": self.previous,
            "next": self.next,
        }


def _int_or_none(value: Any) -> int | None:
    if isinstance(value, bool):
        return None
    return value if isinstance(value, int) else None


# --------------------------------------------------------------------------
# Parsing one file


def split_front_matter(content: str) -> tuple[str | None, str, int]:
    """Return (yaml text, body, line of the first body line).

    The fields are the lines between the first line (---) and the next line
    that is exactly ---. Without them, yaml text is None and body is all.
    """
    lines = content.split("\n")
    if not lines or lines[0] != "---":
        return None, content, 1
    for i in range(1, len(lines)):
        if lines[i] == "---":
            return "\n".join(lines[1:i]), "\n".join(lines[i + 1 :]), i + 2
    return None, content, 1


def unescape_paragraph(text: str) -> str:
    """FORMAT.md 4.3: a backslash at the very start is not part of the text."""
    return text[1:] if text.startswith("\\") else text


def parse_body(body: str, first_line: int, file: str) -> tuple[str, list[Block], list[tuple[int, str]], list[Problem]]:
    """Cut a body into its parts. Returns (location, blocks, links, problems)."""
    problems: list[Problem] = []
    lines = body.split("\n")
    part: str | None = None
    location_lines: list[str] = []
    blocks: list[Block] = []
    links: list[tuple[int, str]] = []
    page: int | None = None
    paragraph: list[str] = []
    paragraph_line = 0
    seen_parts: list[str] = []
    no_text_marker = False

    def flush_paragraph() -> None:
        nonlocal paragraph, no_text_marker
        if not paragraph:
            return
        text = "\n".join(paragraph)
        if text == NO_TEXT_LINE and page is None and not blocks:
            no_text_marker = True
        else:
            if page is None:
                problems.append(Problem("error", "text-without-page", file,
                                        "text stands before the first page mark", paragraph_line))
            blocks.append(Block("paragraph", unescape_paragraph(text), page, paragraph_line))
        paragraph = []

    i = 0
    while i < len(lines):
        line = lines[i]
        lineno = first_line + i
        fence = _FENCE_OPEN.match(line)
        if fence:
            # A block: nothing inside is structure, not even # Text or a page mark.
            flush_paragraph()
            ticks, info = fence.group(1), fence.group(2)
            j = i + 1
            while j < len(lines) and lines[j] != ticks:
                j += 1
            inner = "\n".join(lines[i + 1 : j])
            if j >= len(lines):
                problems.append(Problem("error", "unclosed-block", file,
                                        f"block opened with {ticks}{info} is never closed", lineno))
            if part == "# Text":
                kind = "table" if info == "text" else "code"
                if info not in ("", "text"):
                    problems.append(Problem("warning", "unknown-block-mark", file,
                                            f"block mark {info!r} is not 'text' or nothing", lineno))
                if page is None:
                    problems.append(Problem("error", "text-without-page", file,
                                            "text stands before the first page mark", lineno))
                blocks.append(Block(kind, inner, page, lineno))
            i = j + 1
            continue
        if line in PARTS:
            flush_paragraph()
            if line in seen_parts:
                problems.append(Problem("error", "repeated-part", file, f"{line} appears twice", lineno))
            seen_parts.append(line)
            part = line
            i += 1
            continue
        if part == "# Text":
            mark = _PAGE_MARK.match(line)
            fig = _FIGURE_MARK.match(line)
            if mark:
                flush_paragraph()
                page = int(mark.group(1))
            elif fig:
                flush_paragraph()
                image = _FIGURE_IMAGE.match(lines[i + 1]) if i + 1 < len(lines) else None
                if image is None or image.group(1) != fig.group(1):
                    problems.append(Problem("error", "bad-figure", file,
                                            f"the figure mark of {fig.group(1)} is not followed by its image line",
                                            lineno))
                else:
                    blocks.append(Block("figure", image.group(2), page, lineno, image.group(1), image.group(3)))
                    i += 1
            elif line == "":
                flush_paragraph()
            else:
                if not paragraph:
                    paragraph_line = lineno
                paragraph.append(line)
        else:
            if part == "# Location" and line and not line.startswith("Source:"):
                location_lines.append(line)
            for m in _LINK.finditer(line):
                links.append((lineno, m.group(1)))
        i += 1
    flush_paragraph()

    if "# Text" in seen_parts and not blocks and not no_text_marker:
        problems.append(Problem("warning", "empty-text", file,
                                f"# Text is empty and does not say {NO_TEXT_LINE!r}"))
    return "\n".join(location_lines), blocks, links, problems


# "* `dmcontrol` → [2.1 dmcontrol](0003-2-1-dmcontrol.md) - page 2" (folder form)
# "* `dmcontrol` → [S3] 2.1 dmcontrol - page 2"                    (single file)
_REF_WORDS = r"^\* (?:(`+) ?(.*?) ?\1|-) \u2192 "
_REF_FOLDER = re.compile(_REF_WORDS + r"\[(?:[^\]\\]|\\.)*\]\(([^)\s]+)\) - page (\d+)$")
_REF_SINGLE = re.compile(_REF_WORDS + r"\[S(\d+)\] .* - page (\d+)$")


def parse_refs(body: str) -> list[tuple[str, str, int]]:
    """The items of the # Links part of a section file: (words, target file, page)."""
    out: list[tuple[str, str, int]] = []
    part = None
    fence: str | None = None
    for line in body.split("\n"):
        if fence is not None:
            if line == fence:
                fence = None
            continue
        m = _FENCE_OPEN.match(line)
        if m:
            fence = m.group(1)
            continue
        if line in PARTS:
            part = line
            continue
        if part == "# Links" and (m := _REF_FOLDER.match(line)):
            out.append((m.group(2) or "", m.group(3), int(m.group(4))))
    return out


def node_id_for(path: str) -> str:
    return path[:-3] if path.endswith(".md") else path


def read_node(root: Path, path: str) -> tuple[Node | None, list[Problem]]:
    """Read one file of the bundle. `path` is relative to the bundle root."""
    problems: list[Problem] = []
    try:
        raw = (root / path).read_bytes()
    except OSError as e:
        return None, [Problem("error", "unreadable", path, f"cannot read file: {e.strerror or e}")]
    try:
        content = raw.decode("utf-8")
    except UnicodeDecodeError as e:
        return None, [Problem("error", "not-utf8", path, f"not UTF-8: {e.reason} at byte {e.start}")]
    if "\r" in content:
        problems.append(Problem("warning", "crlf", path, "line ends are not \\n"))
    yaml_text, body, first_line = split_front_matter(content)
    if yaml_text is None:
        return None, problems + [Problem("error", "no-fields", path, "the file does not start with fields between --- lines")]
    try:
        fields = load_fields(yaml_text)
    except _FieldError as e:
        return None, problems + [Problem("error", "bad-fields", path,
                                         f"fields are not valid YAML: {getattr(e, 'problem', e)}",
                                         _field_error_line(e))]
    if not isinstance(fields, dict):
        return None, problems + [Problem("error", "bad-fields", path, "fields are not a mapping")]
    location, blocks, links, body_problems = parse_body(body, first_line, path)
    folder = path.rsplit("/", 1)[0] + "/" if "/" in path else ""
    refs = [Ref(words, node_id_for(folder + target), page) for words, target, page in parse_refs(body)]
    node = Node(id=node_id_for(path), path=path, fields=fields, location=location,
                blocks=blocks, links=links, body=body, refs=refs)
    return node, problems + body_problems


# --------------------------------------------------------------------------
# The bundle


class Bundle:
    """An opened bundle: the document node, the section nodes, the problems."""

    def __init__(self, root: Path, document: Node, sections: list[Node], problems: list[Problem]):
        self.root = root
        self.document = document
        self.sections = sections  # in the order of their file names
        self.problems = problems  # found while reading; check() adds more
        self.nodes: dict[str, Node] = {document.id: document}
        for s in sections:
            if s.id in self.nodes:
                problems.append(Problem("error", "duplicate-id", s.path, f"ID {s.id!r} is used twice"))
            self.nodes.setdefault(s.id, s)
        self._by_number: dict[str, Node] | None = None

    # --- opening ---

    single: bool = False  # True when read from one .htpd file (FORMAT.md section 11)
    figure_data: dict[str, tuple[dict[str, Any], str]] = {}  # single file: id -> (fields, base64)

    def figure(self, figure_id: str) -> tuple[Block, Node] | None:
        """The figure block with this ID ("F12" or "12") and its section."""
        fid = figure_id.upper() if figure_id.upper().startswith("F") else f"F{figure_id}"
        for s in self.sections:
            for b in s.blocks:
                if b.figure == fid:
                    return b, s
        return None

    def figure_png(self, figure_id: str) -> bytes | None:
        """The picture of a figure as PNG bytes, or None when the file does not hold it."""
        import base64

        found = self.figure(figure_id)
        if found is None:
            return None
        block, node = found
        if self.single:
            # "#F3": the picture is stored once, under the first figure that shows it
            key = block.target[1:] if block.target and block.target.startswith("#") else block.figure or ""
            data = self.figure_data.get(key)
            try:
                return base64.b64decode(data[1], validate=True) if data else None
            except ValueError:
                return None
        if not block.target or block.target.startswith("#"):
            return None
        path = (self.root / node.path).parent / block.target
        try:
            path.resolve().relative_to(self.root.resolve())   # never outside the bundle
            return path.read_bytes()
        except (OSError, ValueError):
            return None

    @classmethod
    def open(cls, path: str | Path) -> "Bundle":
        root = Path(path)
        if root.is_file():
            return read_single_file(root)
        if not root.is_dir():
            raise BundleError(f"{root} is not a folder or an HTPD file")
        if not (root / "document.md").is_file():
            raise BundleError(f"{root} has no document.md, so it is not an HTPD bundle")
        problems: list[Problem] = []
        document, p = read_node(root, "document.md")
        problems += p
        if document is None:
            raise BundleError(f"{root}/document.md cannot be read: " + "; ".join(x.message for x in p))
        sections: list[Node] = []
        section_dir = root / "sections"
        if section_dir.is_dir():
            for f in sorted(section_dir.iterdir(), key=_file_order):
                if f.suffix != ".md" or f.name == "index.md" or not f.is_file():
                    continue
                node, p = read_node(root, f"sections/{f.name}")
                problems += p
                if node is not None:
                    sections.append(node)
        else:
            problems.append(Problem("error", "no-sections", "sections/", "the folder sections/ is missing"))
        return cls(root, document, sections, problems)

    # --- finding nodes ---

    def __contains__(self, node_id: str) -> bool:
        return node_id in self.nodes

    def __iter__(self) -> Iterator[Node]:
        return iter(self.sections)

    def __len__(self) -> int:
        return len(self.sections)

    def node(self, node_id: str) -> Node:
        try:
            return self.nodes[node_id]
        except KeyError:
            raise KeyError(f"no node {node_id!r} in the bundle") from None

    def find(self, ref: str) -> Node | None:
        """Find a node by ID, file name, file path, section number or the
        short label of the single file ("S14" or "[S14]")."""
        ref = ref.strip()
        short = re.fullmatch(r"\[?[Ss](\d+)\]?", ref)
        if short and 1 <= int(short.group(1)) <= len(self.sections):
            return self.sections[int(short.group(1)) - 1]
        for candidate in (ref, node_id_for(ref), f"sections/{node_id_for(ref)}"):
            if candidate in self.nodes:
                return self.nodes[candidate]
        if self._by_number is None:
            self._by_number = {}
            for s in self.sections:
                if s.number is not None:
                    self._by_number.setdefault(s.number.lower(), s)
        return self._by_number.get(ref.lower().removeprefix("section ").strip())

    def parent(self, node: Node) -> Node | None:
        return self.nodes.get(node.parent) if node.parent else None

    def children(self, node: Node) -> list[Node]:
        return [self.nodes[c] for c in node.children if c in self.nodes]

    def previous(self, node: Node) -> Node | None:
        return self.nodes.get(node.previous) if node.previous else None

    def next(self, node: Node) -> Node | None:
        return self.nodes.get(node.next) if node.next else None

    def ancestors(self, node: Node) -> list[Node]:
        """From the top-level section down to the parent of `node` (no document)."""
        chain: list[Node] = []
        seen = {node.id}
        current = self.parent(node)
        while current is not None and current.id != DOCUMENT_ID and current.id not in seen:
            seen.add(current.id)
            chain.append(current)
            current = self.parent(current)
        return list(reversed(chain))

    def path_titles(self, node: Node) -> list[str]:
        """Document title, then the titles down to this node."""
        return [self.document.title] + [a.title for a in self.ancestors(node)] + [node.title]

    def walk(self, start: Node | None = None, depth: int = 0) -> Iterator[tuple[Node, int]]:
        """The tree in document order: (node, depth). Depth 0 = top level."""
        start = start or self.document
        seen: set[str] = set()
        stack = [(c, depth) for c in reversed(self.children(start))]
        while stack:
            n, d = stack.pop()
            if n.id in seen:  # a broken bundle can have cycles
                continue
            seen.add(n.id)
            yield n, d
            stack.extend((c, d + 1) for c in reversed(self.children(n)))

    # --- facts of the document ---

    @property
    def title(self) -> str:
        return self.document.title

    @property
    def page_count(self) -> int | None:
        return _int_or_none(self.document.htpd.get("pages"))

    @property
    def source_file(self) -> str | None:
        value = self.document.htpd.get("source_file")
        return None if value is None else str(value)

    @property
    def source_sha256(self) -> str | None:
        value = self.document.htpd.get("source_sha256")
        return None if value is None else str(value)

    @property
    def name(self) -> str:
        return self.root.name.removesuffix(".htpd") if self.single else self.root.name

    def contents(self) -> list[dict[str, Any]]:
        """The full tree as a flat list in document order, with depth."""
        return [dict(n.summary(), depth=d) for n, d in self.walk()]


def _file_order(f: Path) -> tuple[int, str]:
    """NNNN has at least four digits: 10000 comes after 9999, not before."""
    digits = f.name.split("-", 1)[0]
    return (int(digits) if digits.isdigit() else 1 << 62, f.name)


SINGLE_FILE_MAGIC = "---\nhtpd_file: "
LINKS_MARK = "<!-- htpd links -->"
_SECTION_MARK = re.compile(r"^<!-- htpd section (\{.*\}) -->$")
_SECTION_HEADING = re.compile(r"^## \[S(\d+)\] (.*)$")
_FOOTNOTE = re.compile(r"^\[\^source-pdf\]: ")


def read_single_file(path: Path) -> Bundle:
    """Read the single-file form of a bundle (one .htpd file) into the same
    nodes as a bundle folder: the IDs, the tree, the order and the text with
    its pages are the same."""
    import json

    try:
        content = path.read_bytes().decode("utf-8")
    except (OSError, UnicodeDecodeError) as e:
        raise BundleError(f"{path} cannot be read: {e}") from None
    if not content.startswith(SINGLE_FILE_MAGIC):
        raise BundleError(f"{path} is not an HTPD file (it does not start with 'htpd_file:')")
    yaml_text, body, first_line = split_front_matter(content)
    try:
        head = load_fields(yaml_text or "")
    except _FieldError as e:
        raise BundleError(f"{path}: the fields at the top are not valid YAML: {e}") from None
    if not isinstance(head, dict):
        raise BundleError(f"{path}: the fields at the top are not a mapping")
    fname = path.name
    problems: list[Problem] = []
    lines = body.split("\n")

    # The pictures at the end (FORMAT.md 4.5): cut them off before the sections.
    figure_data: dict[str, tuple[dict[str, Any], str]] = {}
    fence_at: str | None = None
    for i, line in enumerate(lines):
        if fence_at is not None:
            if line == fence_at:
                fence_at = None
            continue
        m = _FENCE_OPEN.match(line)
        if m:
            fence_at = m.group(1)
        elif line == FIGURES_PART:
            tail, lines = lines[i + 1:], lines[:i]
            while lines and lines[-1] == "":
                lines.pop()
            k = 0
            while k < len(tail):
                fm = _FIGURE_DATA.match(tail[k])
                if fm and k + 1 < len(tail) and tail[k + 1] == "```base64":
                    end = k + 2
                    while end < len(tail) and tail[end] != "```":
                        end += 1
                    try:
                        fields = json.loads(fm.group(1))
                    except ValueError:
                        fields = {}
                    if isinstance(fields, dict) and isinstance(fields.get("id"), str):
                        figure_data[fields["id"]] = (fields, "".join(tail[k + 2:end]))
                    else:
                        problems.append(Problem("error", "bad-figure", fname, "a picture under # Figures has "
                                                "fields that are not valid JSON", first_line + i + 1 + k))
                    k = end + 1
                else:
                    k += 1
            break

    # Cut the body at the section marks; inside a code block nothing is a mark.
    marks: list[tuple[int, dict[str, Any]]] = []
    fence: str | None = None
    for i, line in enumerate(lines):
        if fence is not None:
            if line == fence:
                fence = None
            continue
        m = _FENCE_OPEN.match(line)
        if m:
            fence = m.group(1)
            continue
        m = _SECTION_MARK.match(line)
        if m:
            try:
                fields = json.loads(m.group(1))
                if not isinstance(fields, dict):
                    raise ValueError("not an object")
            except ValueError as e:
                problems.append(Problem("error", "bad-fields", fname, f"section fields are not valid JSON: {e}",
                                        first_line + i))
                continue
            marks.append((i, fields))

    source = {"source_file": head.get("source_file"), "source_sha256": head.get("source_sha256")}
    sections: list[Node] = []
    pending_refs: list[list[tuple[str, int, int]]] = []
    for k, (i, f) in enumerate(marks):
        end = marks[k + 1][0] if k + 1 < len(marks) else len(lines)
        chunk = lines[i + 1:end]
        title = ""
        j = 0
        if chunk and (h := _SECTION_HEADING.match(chunk[0])):
            title = h.group(2)
            j = 1
        else:
            problems.append(Problem("error", "missing-part", fname, "a section mark is not followed by its "
                                    "'## [S<n>] title' line", first_line + i + 1))
        while j < len(chunk) and (chunk[j] == "" or chunk[j].startswith("Path: ")):
            j += 1
        text_lines = chunk[j:]
        if k + 1 == len(marks):  # the file ends with the footnote of the source
            while text_lines and (text_lines[-1] == "" or _FOOTNOTE.match(text_lines[-1])):
                text_lines.pop()
        # The links of the section follow its text, after "<!-- htpd links -->"
        # (outside a block: inside one nothing is a mark).
        ref_lines: list[str] = []
        fence = None
        for t, line in enumerate(text_lines):
            if fence is not None:
                if line == fence:
                    fence = None
                continue
            m = _FENCE_OPEN.match(line)
            if m:
                fence = m.group(1)
            elif line == LINKS_MARK:
                ref_lines = text_lines[t + 1:]
                text_lines = text_lines[:t]
                break
        pending_refs.append([(m.group(2) or "", int(m.group(3)), int(m.group(4)))
                             for line in ref_lines if (m := _REF_SINGLE.match(line))])
        node_id = str(f.get("id", f"sections/{k + 1:04d}"))
        pages = f.get("pages") if isinstance(f.get("pages"), list) and len(f.get("pages")) == 3 else [None] * 3
        htpd = {"version": head.get("htpd_file"), "node": "section", "id": node_id, "order": f.get("n"),
                "level": f.get("level"), "page_start": pages[0], "page_end": pages[1],
                "span_page_end": pages[2], "parent": f.get("parent"), "children": [], **source}
        if f.get("number") is not None:
            htpd["number"] = f.get("number")
        if isinstance(f.get("ocr"), list):
            htpd["ocr_pages"] = f.get("ocr")
        text_body = "# Text\n\n" + "\n".join(text_lines)
        _, blocks, _, p = parse_body(text_body, first_line + i + 1 + j - 2, fname)
        problems += p
        sections.append(Node(id=node_id, path=node_id + ".md", fields={"type": "Section", "title": title,
                                                                       "htpd": htpd}, blocks=blocks,
                             body=text_body))
    # The links name their targets by [S<n>].
    by_n = {s.htpd.get("order"): s.id for s in sections}
    for node, refs in zip(sections, pending_refs):
        for words, n, page in refs:
            if n in by_n:
                node.refs.append(Ref(words, by_n[n], page))
            else:
                problems.append(Problem("error", "broken-link", fname, f"a link of {node.id} leads to [S{n}], "
                                        "which is not in the file"))
    # The order and the tree, as a bundle folder writes them.
    by_id = {s.id: s for s in sections}
    top: list[str] = []
    for n, s in enumerate(sections):
        h = s.htpd
        if n > 0:
            h["previous"] = sections[n - 1].id
        if n + 1 < len(sections):
            h["next"] = sections[n + 1].id
        parent = h.get("parent")
        if parent == DOCUMENT_ID:
            top.append(s.id)
        elif parent in by_id:
            by_id[parent].htpd["children"].append(s.id)
    doc_fields = {"type": "Document", "title": head.get("title", path.stem),
                  "htpd": {"version": head.get("htpd_file"), "node": "document", "id": DOCUMENT_ID,
                           "pages": head.get("pages"), "sections": head.get("sections"), "children": top,
                           **source}}
    document = Node(id=DOCUMENT_ID, path=fname, fields=doc_fields)
    b = Bundle(path, document, sections, problems)
    b.single = True
    b.figure_data = figure_data
    for s in sections:
        for fb in s.figures:
            key = fb.target[1:] if fb.target and fb.target.startswith("#") else fb.figure
            if key not in figure_data:
                problems.append(Problem("error", "missing-figure", fname,
                                        f"the picture of {fb.figure} is not under # Figures", fb.line))
    return b


def open_bundle(path: str | Path) -> Bundle:
    return Bundle.open(path)
