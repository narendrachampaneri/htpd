"""Check the questions written for the training documents.

    python -m model.check_questions [FILE.jsonl ...] [--bundles eval/bundles]

Every question must name a section that exists in the bundle of its document,
and that section must hold the exact words of the answer (the rules of
`eval.questions.validate`). A question about a test or tuning document is
refused (AGENTS.md rule 10). A document whose bundle is not there is named and
counted as not checked (`eval/get_docs.sh --list model/docs.list` makes them).
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from eval.questions import load, validate
from htpd_reader import open_bundle

from .questions import ROOT, TRAIN_QUESTIONS, refuse_test_documents, test_documents


def check(files: list[Path], bundles_dir: Path) -> tuple[int, list[str], list[str]]:
    """(questions that hold, what is wrong, documents without a bundle)."""
    good, wrong, missing = 0, [], []
    by_name: dict[str, list] = {}
    for q in load(files):
        by_name.setdefault(q.bundle, []).append(q)
    forbidden, _ = test_documents()
    for name, qs in by_name.items():
        if name in forbidden:
            wrong.append(f"{name}: a test or tuning document has no place in the training questions")
            continue
        path = bundles_dir / f"{name}.htpd"
        if not path.exists():
            missing.append(name)
            continue
        b = open_bundle(path)
        refuse_test_documents({name: b})  # also by the SHA-256 of its PDF
        for q in qs:
            why = validate(b, q)
            if why:
                wrong.append(f"{q.id}: {'; '.join(why)}")
            else:
                good += 1
    return good, wrong, missing


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("files", nargs="*", type=Path)
    ap.add_argument("--bundles", type=Path, default=ROOT / "eval" / "bundles")
    a = ap.parse_args(argv)
    good, wrong, missing = check(a.files or sorted(TRAIN_QUESTIONS.glob("*.jsonl")), a.bundles)
    for w in wrong:
        print(w)
    if missing:
        print("not checked, no bundle: " + ", ".join(missing))
    print(f"{good} questions hold, {len(wrong)} do not")
    return 1 if wrong or not good else 0


if __name__ == "__main__":
    sys.exit(main())
