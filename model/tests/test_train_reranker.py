"""Tests of the training of the re-ranker (model/train_reranker.py): what it learns from, and what it holds back."""

from __future__ import annotations

import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

try:
    import numpy as np
except ImportError:  # only the training needs numpy
    np = None

from eval.questions import Question, save
from htpd_reader import open_bundle
from htpd_reader.rerank import FEATURES, Reranker
from reader.tests.bundlegen import P, Sec, make_bundle

THINGS = ("clock", "timer", "bridge", "socket", "sensor", "filter")


@unittest.skipIf(np is None, "the training needs numpy")
class Training(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.t = Path(self._tmp.name)
        self.paths, self.questions = [], []
        for doc in ("one", "two", "three"):
            path = make_bundle(self.t / f"{doc}.htpd", [
                Sec(f"{i} The {w}", blocks=[P(i, f"The {w} of board {doc} starts after {i} ms. It has a {w} input.")])
                for i, w in enumerate(THINGS, 1)] + [Sec("7 Copy", blocks=[P(7, f"The clock of board {doc} starts after 1 ms.")])])
            ids = [s.id for s in open_bundle(path).sections]
            qs = [Question(f"{doc}-1", doc, 1, "When does the clock of the board start?", f"The clock of board {doc} starts after 1 ms.", [ids[0]], [1]),
                  Question(f"{doc}-2", doc, 3, "When do the timer and the bridge of the board start?",
                           [f"The timer of board {doc} starts after 2 ms.", f"The bridge of board {doc} starts after 3 ms."], ids[1:3], [2, 3])]
            save(self.t / f"{doc}.jsonl", qs)
            self.paths.append(path)
            self.questions.append(self.t / f"{doc}.jsonl")

    def data(self):
        from model.train_reranker import examples

        with contextlib.redirect_stderr(io.StringIO()):
            return examples(self.paths, self.questions)

    def test_written_questions_teach_with_all_their_sections(self) -> None:
        from model.train_reranker import SOURCE_WEIGHT

        d = self.data()
        written = [i for i, f in enumerate(d.file) if f]
        self.assertEqual(len(written), 6)
        self.assertEqual({d.w[i] for i in written}, {SOURCE_WEIGHT["file"]})
        self.assertEqual([int(d.y[i].sum()) for i in written], [1, 2] * 3)  # a question for two sections has two right ones
        # "7 Copy" says the same as the right section of the first question: it is no candidate there
        self.assertEqual([len(d.x[i]) for i in written][:2], [6, 7])

    def test_a_document_held_back_is_never_learned_from(self) -> None:
        import model.train_reranker as t

        d = self.data()
        seen: list[set[str]] = []
        real = t.train

        def spy(data, idx, *a):
            seen.append({data.doc[q] for q in idx})
            return real(data, idx, *a)

        t.train, families = spy, t.FAMILIES
        t.FAMILIES = ({"one", "three"},)  # they share text
        try:
            with contextlib.redirect_stdout(io.StringIO()) as out:
                before, after = t.leave_one_out(d, nets=1)
        finally:
            t.train, t.FAMILIES = real, families
        self.assertEqual(seen, [{"two"}, {"one", "three"}])
        self.assertEqual((len(before), len(after)), (6, 6))  # the written questions only
        self.assertIn("one+three", out.getvalue())

    def test_the_weights_it_writes_are_the_ones_the_reader_loads(self) -> None:
        from model.train_reranker import NETS, main

        out = self.t / "w.json"
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(main([*map(str, self.paths), "--questions", *map(str, self.questions), "--out", str(out)]), 0)
        data = json.loads(out.read_text(encoding="utf-8"))
        self.assertEqual((data["features"], len(data["nets"]), data["written"]), (list(FEATURES), NETS, 6))
        self.assertIsNotNone(Reranker.load(out))


if __name__ == "__main__":
    unittest.main()
