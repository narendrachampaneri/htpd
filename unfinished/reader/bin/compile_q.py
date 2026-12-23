"""raw/NAME.txt  ->  model/questions/NAME.jsonl, every question checked with eval.questions.validate.
A raw line:  SECTION[,SECTION] ;; KIND ;; question ;; exact words of the answer [@@ second part]"""
import json, re, sys
from pathlib import Path
W = Path("/tmp/htpd-work/wt/reader")
sys.path[:0] = [str(W / "reader"), str(W)]
from htpd_reader import open_bundle
from eval.questions import Question, answer_pages, norm, save, validate
R = Path("/tmp/htpd-work/reader-work")
out_dir = Path(sys.argv[2]) if len(sys.argv) > 2 else R / "q"; out_dir.mkdir(exist_ok=True)
PREFIX = {"riscv-isa": "isa", "neorv32": "neo", "openrisc": "or1k", "pulpissimo": "pulpissimo", "pulpino": "pulpino", "devicetree": "dt",
          "riscv-sbi": "sbi", "riscv-psabi": "psabi", "riscv-plic": "plic", "zipcpu": "zip", "wishbone": "wb", "bbb-srm": "bbb"}
names = sys.argv[1].split(",") if len(sys.argv) > 1 and sys.argv[1] != "all" else [p.stem for p in sorted((R / "raw").glob("*.txt"))]
total = bad = 0
for n in names:
    p = R / "train" / f"{n}.htpd"
    b = open_bundle(p if p.exists() else W / "eval/bundles" / f"{n}.htpd")
    qs = []
    for k, line in enumerate((R / "raw" / f"{n}.txt").read_text().splitlines(), 1):
        if not line.strip() or line.startswith("//"): continue
        f = [x.strip() for x in line.split(";;")]
        if len(f) != 4: print(f"{n}:{k}: not 4 fields: {line[:80]}"); bad += 1; continue
        secs = [b.sections[int(x) - 1].id for x in f[0].split(",")]; parts = [x.strip() for x in f[3].split("@@")]
        pages = sorted({pg for a in parts for s in secs for pg in answer_pages(b, s, a)})
        q = Question(f"{PREFIX[n]}-{len(qs) + 1:03}", n, int(f[1]), f[2], parts if len(parts) > 1 else parts[0], secs, pages, False, "claude")
        why = validate(b, q)
        others = [i for i, s in enumerate(b.sections, 1) if s.id not in secs and all(norm(a) in norm(s.text) for a in parts)]
        if why: bad += 1; print(f"{n}:{k}: {f[2][:70]} -> {'; '.join(why)[:230]}")
        elif others: print(f"{n}:{k}: note: the answer also stands in {others[:6]}: {f[2][:60]}")
        qs.append(q); total += 1
    save(out_dir / f"{n}.jsonl", qs)
    from collections import Counter
    print(f"{n}: {len(qs)} questions, kinds {dict(Counter(q.kind for q in qs))}, sections {len({s for q in qs for s in q.gold_sections})}")
print(total, "questions,", bad, "bad")
