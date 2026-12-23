"""Training questions made by rules from TRAINING documents only.

The re-ranker (model/train_reranker.py) learns from questions whose right
section is known because the question was made from it, by fixed rules (no
AI):

* the title of a section ("Where is Clock tree described?");
* a row and a column of a table ("What is the Reset of READY?");
* a technical term that stands in few sections ("What is mstatus?");
* question files written for training documents (`file_questions`).

A question that two sections answer alike teaches nothing but chance, so none
is made from a title that stands twice, from a row and column that another
section has too, or from a term that two sections use equally often.

A bundle whose name is a test or tuning document in eval/docs.list, or
whose source SHA-256 is the one of such a document, is refused: nothing from
them is ever used for training (AGENTS.md rule 10).
"""

from __future__ import annotations

import hashlib
import re
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
from typing import Iterator

from htpd_reader import Bundle
from htpd_reader.bundle import Block, cell_span

ROOT = Path(__file__).resolve().parents[1]
DOCS_LIST = ROOT / "eval" / "docs.list"
TRAIN_QUESTIONS = ROOT / "model" / "train_questions"  # written for training documents, one file per document

_TERM = re.compile(r"\b(?:[A-Za-z]+_[A-Za-z0-9_]+|[a-z]+[A-Z][A-Za-z0-9]*|[A-Z]{3,}[0-9]*|[a-z]{2,}[0-9]+[a-z0-9]*)\b")
_NUMBER_PREFIX = re.compile(r"^(?:appendix\s+)?[A-Z]?\d+(?:\.\d+)*\s+|^[A-Z](?:\.\d+)+\s+", re.IGNORECASE)


class TestDocumentError(Exception):
    pass


@dataclass(frozen=True)
class Q:
    question: str
    gold: str  # section ID
    source: str  # title, table, term, file
    also: tuple[str, ...] = ()  # more right sections: a question that needs two
    same: tuple[str, ...] = ()  # sections that hold the same words of the answer: neither right nor wrong


def h(text: str) -> int:
    return int(hashlib.sha256(text.encode("utf-8")).hexdigest(), 16)


# --------------------------------------------------------------------------
# guarding the test split


def test_documents(docs_list: Path = DOCS_LIST) -> tuple[set[str], set[str]]:
    """Names and pinned SHA-256 values of the test and tuning documents."""
    names, shas = set(), set()
    if docs_list.is_file():
        for line in docs_list.read_text(encoding="utf-8").split("\n"):
            parts = line.split("#", 1)[0].split()
            if len(parts) >= 2 and parts[1] in ("test", "tune"):
                names.add(parts[0])
                if len(parts) >= 3 and parts[2] != "-":
                    shas.add(parts[2].lower())
    return names, shas


def refuse_test_documents(bundles: dict[str, Bundle], docs_list: Path = DOCS_LIST) -> None:
    names, shas = test_documents(docs_list)
    for name, b in bundles.items():
        if name in names or (b.source_sha256 or "").lower() in shas:
            raise TestDocumentError(f"{name} is a test or tuning document: it is never used for training")


# --------------------------------------------------------------------------
# questions made by rules


def bare_title(title: str) -> str:
    return _NUMBER_PREFIX.sub("", title).strip()


def title_questions(b: Bundle) -> Iterator[Q]:
    templates = ("What does the document say about {t}?", "Where is {t} described?",
                 "How does {t} work?", "Explain {t}.")
    often = Counter(bare_title(s.title).lower() for s in b.sections)
    for s in b.sections:
        t = bare_title(s.title)
        if often[t.lower()] > 1:
            continue
        # a title the author did not write ("Page 5", "... - pages 12-13") makes no question
        if s.heading_from in ("none", "pages") or len(t) < 4 or not s.blocks or t.lower() in ("introduction", "overview"):
            continue
        yield Q(templates[h(s.id) % len(templates)].format(t=t), s.id, "title")


def table_cells(blk: Block) -> Iterator[tuple[str, str]]:
    """(key, name of a column) of every cell of a table that holds a value: the
    key is the first cell of its row. A row under a merged first cell has no
    key of its own, and a key that covers several rows has several values."""
    rows = blk.table_rows()
    names = [[cell_span(c)[0].strip() for c in r.text.split(" | ")] for r in rows if r.is_header]
    if not names:
        return
    width = len(names[0])
    # the lowest name of a column: "Max" below "Rates"
    header = [next((row[j] for row in reversed(names) if j < len(row) and row[j]), "") for j in range(width)]
    for r in rows:
        row = r.text.split(" | ")
        if r.is_header or len(row) != width:
            continue
        key, _, down = cell_span(row[0])
        key = key.strip()
        if down or not re.search(r"[A-Za-z]", key) or len(key) > 40:
            continue
        for j in range(1, width):
            if re.search(r"[A-Za-z]", header[j]) and row[j].strip():
                yield key, header[j]


def table_questions(b: Bundle, per_table: int = 3) -> Iterator[Q]:
    where: dict[tuple[str, str], set[str]] = {}
    tables = [(s, list(table_cells(blk))) for s in b.sections for blk in s.blocks if blk.kind == "table"]
    for s, cells in tables:
        for key, name in cells:
            where.setdefault((key.lower(), name.lower()), set()).add(s.id)
    for s, cells in tables:
        made = 0
        by_key: dict[str, list[str]] = {}
        for key, name in cells:
            by_key.setdefault(key, []).append(name)
        for key, columns in by_key.items():
            only_here = [c for c in columns if len(where[key.lower(), c.lower()]) == 1]
            if made >= per_table or not only_here:
                continue
            yield Q(f"What is the {only_here[h(s.id + key) % len(only_here)]} of {key}?", s.id, "table")
            made += 1


def term_questions(b: Bundle, per_section: int = 3, max_sections: int = 3) -> Iterator[Q]:
    where: dict[str, Counter[str]] = {}
    for s in b.sections:
        for blk in s.blocks:
            for m in _TERM.finditer(blk.text):
                where.setdefault(m.group(0), Counter())[s.id] += 1
    per: Counter[str] = Counter()
    templates = ("What is {t}?", "What does {t} do?", "Where is {t} defined?")
    for term in sorted(where):
        c = where[term]
        if len(c) > max_sections:
            continue
        (gold, n), *rest = c.most_common(2)
        if rest and rest[0][1] == n:
            continue
        if per[gold] >= per_section:
            continue
        per[gold] += 1
        yield Q(templates[h(term) % len(templates)].format(t=term), gold, "term")


def file_questions(b: Bundle, name: str, paths: list[Path]) -> Iterator[Q]:
    from eval.questions import load, norm, validate

    texts: dict[str, str] = {}
    for q in load(paths):
        if q.bundle != name or q.kind == 4:
            continue
        if validate(b, q):
            continue
        if not texts:
            texts = {s.id: norm(s.text) for s in b.sections}
        answers = [norm(a) for a in q.answers]
        same = tuple(i for i, t in texts.items() if i not in q.gold_sections and all(a in t for a in answers))
        yield Q(q.question, q.gold_sections[0], "file", tuple(q.gold_sections[1:]), same)


def rule_questions(b: Bundle) -> list[Q]:
    """All questions the rules make from one bundle."""
    return [*title_questions(b), *table_questions(b), *term_questions(b)]
