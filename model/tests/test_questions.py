"""Tests of the training questions made by rules (model/questions.py)."""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from htpd_reader import open_bundle

from model.questions import (TestDocumentError, bare_title, file_questions, refuse_test_documents,
                             rule_questions, table_questions, term_questions, title_questions)

ROOT = Path(__file__).resolve().parents[2]
SAMPLE = ROOT / "examples" / "sample.htpd"


class Questions(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls._tmp = tempfile.TemporaryDirectory()
        cls.t = Path(cls._tmp.name)
        cls.b = open_bundle(SAMPLE)

    @classmethod
    def tearDownClass(cls) -> None:
        cls._tmp.cleanup()

    def test_refuses_test_documents_by_name_and_checksum(self) -> None:
        docs = self.t / "docs.list"
        docs.write_text("sample train - -\nother test - -\n")
        refuse_test_documents({"sample": self.b}, docs)   # a training document is fine
        with self.assertRaises(TestDocumentError):
            refuse_test_documents({"other": self.b}, docs)
        pinned = self.t / "pinned.list"
        pinned.write_text(f"renamed test {self.b.source_sha256} -\n")
        with self.assertRaises(TestDocumentError):
            refuse_test_documents({"sample": self.b}, pinned)

    def test_refuses_tuning_documents(self) -> None:
        tune = self.t / "tune.list"
        tune.write_text(f"tuned tune {self.b.source_sha256} -\n")
        with self.assertRaises(TestDocumentError):
            refuse_test_documents({"tuned": self.b}, tune)
        with self.assertRaises(TestDocumentError):
            refuse_test_documents({"sample": self.b}, tune)

    def test_rules(self) -> None:
        self.assertEqual(bare_title("2.1.1 Limits"), "Limits")
        self.assertEqual(bare_title("Appendix A Register map"), "Appendix A Register map")
        self.assertEqual(bare_title("A.1 Status register"), "Status register")
        tq = {q.question for q in table_questions(self.b)}
        self.assertTrue(any(q.startswith("What is the") and " of " in q for q in tq))
        self.assertTrue(all(q.gold != "sections/0001-front-matter" for q in title_questions(self.b)))
        terms = {q.question for q in term_questions(self.b)}
        self.assertTrue(any("READY" in q or "DERATE" in q or "EVSE" in q for q in terms), terms)
        self.assertEqual({q.source for q in rule_questions(self.b)}, {"title", "table", "term"})
        ids = {s.id for s in self.b.sections}
        self.assertTrue(all(q.gold in ids for q in rule_questions(self.b)))

    def small(self, name: str, sections) -> object:
        from reader.tests.bundlegen import make_bundle

        return open_bundle(make_bundle(self.t / name, sections))

    def test_table_questions_know_merged_cells(self) -> None:
        from reader.tests.bundlegen import Sec, T

        b = self.small("merged.htpd", [Sec("1 Clocks", 1, [T(1, "\n".join([
            "Name [=] | Rates (MHz) [>] |  | Remark [=]", " | Max | Min | ",
            "core_clk [=] | 100 | 10 | fast part", " | 80 | 20 | slow part", "bus_clk | 50 | 5 | the bus"]))])])
        got = [(q.question, q.source) for q in table_questions(b)]
        # no mark in a question; "core_clk" has two values, so only "bus_clk" is asked for
        self.assertEqual(len(got), 1)
        self.assertIn(got[0][0], {f"What is the {c} of bus_clk?" for c in ("Max", "Min", "Remark")})

    def test_no_question_that_two_sections_answer_alike(self) -> None:
        from reader.tests.bundlegen import P, Sec, T

        b = self.small("twice.htpd", [
            Sec("1 First register", 1, [T(1, "Bit | Name | Reset\nEN | Enable | 0\nDIV | Divider | 7")]),
            Sec("2 Second register", 1, [T(2, "Bit | Name | Reset\nEN | Enable | 1\nMUX | Source | 2")]),
            Sec("3 Encoding", 1, [P(3, "Here CFG_A stands once, and CFG_B twice: CFG_B.")]),
            Sec("4 Encoding", 1, [P(4, "Here CFG_A stands once, and CFG_B once.")]),
        ])
        keys = {q.question.rsplit(" of ", 1)[1] for q in table_questions(b)}
        self.assertEqual(keys, {"DIV?", "MUX?"})
        self.assertEqual({q.question for q in title_questions(b) if "Encoding" in q.question}, set())
        terms = {t: q.gold for q in term_questions(b) for t in ("CFG_A", "CFG_B") if t in q.question}
        self.assertEqual(terms, {"CFG_B": b.sections[2].id})

    def test_questions_are_stable(self) -> None:
        self.assertEqual(rule_questions(self.b), rule_questions(open_bundle(SAMPLE)))

    def test_question_files_are_used(self) -> None:
        from eval.questions import Question, save

        qf = self.t / "q.jsonl"
        save(qf, [Question("x1", "sample", 1, "When is the current lowered?", "If the temperature exceeds 85 °C",
                           ["sections/0011-3-1-thermal-derating"], [3]),
                  Question("x2", "sample", 1, "Bad one?", "words that are not there",
                           ["sections/0011-3-1-thermal-derating"], [3])])
        got = {q.question for q in file_questions(self.b, "sample", [qf])}
        self.assertEqual(got, {"When is the current lowered?"})   # a question whose answer is not in the file is left out

    def test_check_finds_a_wrong_section_and_a_test_document(self) -> None:
        import shutil

        from eval.questions import Question, save

        from model.check_questions import check, main

        bundles = self.t / "bundles"
        shutil.copytree(SAMPLE, bundles / "sample.htpd", dirs_exist_ok=True)
        good = Question("g", "sample", 1, "When does it slow down?", "If the temperature exceeds 85 °C",
                        ["sections/0011-3-1-thermal-derating"], [3])
        ok, bad = self.t / "ok.jsonl", self.t / "bad.jsonl"
        save(ok, [good])
        self.assertEqual(check([ok], bundles), (1, [], []))
        self.assertEqual(main([str(ok), "--bundles", str(bundles)]), 0)
        save(bad, [Question("w", "sample", 1, "Where?", "If the temperature exceeds 85 °C", ["sections/0099-none"], [3]),
                   Question("t", "riscv-debug", 1, "What?", "words", ["sections/0001-x"], [1]),
                   Question("m", "not-there", 1, "What?", "words", ["sections/0001-x"], [1])])
        n, wrong, missing = check([bad], bundles)
        self.assertEqual((n, len(wrong), missing), (0, 2, ["not-there"]))
        self.assertIn("is not in the bundle", wrong[0])
        self.assertIn("riscv-debug: a test or tuning document", wrong[1])
        self.assertEqual(main([str(bad), "--bundles", str(bundles)]), 1)

    def test_the_written_questions_belong_to_listed_training_documents(self) -> None:
        from eval.harness import doc_splits
        from eval.questions import load

        from model.questions import TRAIN_QUESTIONS, test_documents

        files = sorted(TRAIN_QUESTIONS.glob("*.jsonl"))
        qs = load(files)  # refuses a line that is no question, and an ID used twice
        self.assertGreaterEqual(len(qs), 250)
        listed = {n for path in (ROOT / "eval" / "docs.list", ROOT / "model" / "docs.list")
                  for n, split in doc_splits(path).items() if split == "train"}
        self.assertLessEqual({q.bundle for q in qs}, listed)
        self.assertEqual({q.bundle for q in qs}, {f.stem for f in files})
        names, shas = test_documents()
        for line in (ROOT / "model" / "docs.list").read_text(encoding="utf-8").splitlines():
            if line.strip() and not line.startswith("#"):
                name, split, sha, url, licence, version = line.split()
                self.assertEqual((split, len(sha)), ("train", 64), name)
                self.assertNotIn(name, names)
                self.assertNotIn(sha, shas)
                self.assertTrue(url.startswith("https://") and licence and version, name)


if __name__ == "__main__":
    unittest.main()
