import sys
from collections import Counter
from pathlib import Path
W = Path("/tmp/htpd-work/wt/reader")
sys.path[:0] = [str(W / "reader"), str(W)]
from htpd_reader import open_bundle
from model.questions import rule_questions
R = Path("/tmp/htpd-work/reader-work")
for p in [W / "eval/bundles" / f"{n}.htpd" for n in ("riscv-isa",)] + sorted((R / "train").glob("*.htpd")):
    b = open_bundle(p)
    heads = Counter(s.heading_from for s in b.sections)
    tab = sum(1 for s in b.sections for x in s.blocks if x.kind == "table")
    rows = sum(len(x.rows()) for s in b.sections for x in s.blocks if x.kind == "table")
    words = sum(len(s.text.split()) for s in b.sections)
    src = Counter(q.source for q in rule_questions(b))
    print(f"{p.name.removesuffix('.htpd'):12} pages {b.page_count:4} sections {len(b.sections):4} words {words:7} tables {tab:4} rows {rows:5} headings {dict(heads)} rule questions {dict(src)}")
