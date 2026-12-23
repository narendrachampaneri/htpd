"""Tests of the retriever (words, tree, numbers, fusion, not found) and the packer."""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from htpd_reader import open_bundle
from htpd_reader.ask import Asker
from htpd_reader.bm25 import BM25
from htpd_reader.packer import NOT_FOUND, pack
from htpd_reader.retriever import Retriever, Settings
from htpd_reader.tokens import count_tokens, plain_words, question_words

from reader.tests.bundlegen import P, Sec, T, make_bundle

ROOT = Path(__file__).resolve().parents[2]
SAMPLE = ROOT / "examples" / "sample.htpd"
WORDS_ONLY = Settings(tree=False, numbers=False)


class Manual(unittest.TestCase):
    """A small technical manual where each part of the retriever matters."""

    @classmethod
    def setUpClass(cls) -> None:
        cls._tmp = tempfile.TemporaryDirectory()
        cls.root = make_bundle(Path(cls._tmp.name) / "m.htpd", [
            Sec("1 Debug module", number="1", blocks=[P(1, "The DebugModule talks to the hart.")]),
            Sec("1.1 Abstract commands", level=2, number="1.1",
                blocks=[P(1, "Write the command register to start it.")]),
            Sec("1.2 Registers", level=2, number="1.2",
                blocks=[T(2, "Name | Address | Reset\ndmcontrol | 0x10 | 0\nabstractcs | 0x16 | 0")]),
            Sec("2 Calling convention", number="2",
                blocks=[P(3, "The __arm_sme_state routine saves ZA. Version 3.14.2 adds it.")]),
            Sec("2.1 Return values", level=2, number="2.1",
                blocks=[P(3, "Values come back in x0 and x1.")]),
            Sec("3 Trace", number="3", blocks=[P(4, "Trace is optional and has no registers of its own.")]),
        ], pages=4)
        cls.b = open_bundle(cls.root)

    @classmethod
    def tearDownClass(cls) -> None:
        cls._tmp.cleanup()

    def top(self, question: str, settings: Settings = Settings()) -> str | None:
        cands = Retriever(self.b, settings).retrieve(question).candidates
        return cands[0].node.title if cands else None

    def test_words(self) -> None:
        self.assertEqual(self.top("reset value of dmcontrol", WORDS_ONLY), "1.2 Registers")
        self.assertEqual(self.top("Which registers return values?", WORDS_ONLY), "2.1 Return values")

    def test_technical_tokens(self) -> None:
        plain = Settings(tree=False, numbers=False, technical=False)
        self.assertEqual(self.top("sme state", WORDS_ONLY), "2 Calling convention")
        self.assertIsNone(self.top("sme state", plain))
        self.assertEqual(self.top("version 3.14.2", WORDS_ONLY), "2 Calling convention")
        self.assertEqual(self.top("debug module hart", WORDS_ONLY), "1 Debug module")

    def test_tree_finds_the_place(self) -> None:
        # "abstract command" + "debug": the path of 1.1 holds both words, its text neither
        q = "How do I start a debug abstract command?"
        r = Retriever(self.b, Settings(words=False, numbers=False)).retrieve(q)
        self.assertEqual(r.candidates[0].node.title, "1.1 Abstract commands")
        self.assertIn("tree", r.candidates[0].ranks)

    def test_section_number_goes_first(self) -> None:
        self.assertEqual(self.top("What does section 2.1 say?"), "2.1 Return values")
        only_numbers = Settings(words=False, tree=False)
        self.assertEqual(self.top("Explain clause 1.2 please", only_numbers), "1.2 Registers")
        self.assertIsNone(self.top("Explain clause 1.2 please", Settings(words=False, tree=False,
                                                                       numbers=False)))

    def test_fusion_keeps_ranks_of_each_list(self) -> None:
        r = Retriever(self.b, Settings()).retrieve("abstract command register")
        self.assertTrue(all(c.ranks for c in r.candidates))
        self.assertEqual(r.candidates, sorted(r.candidates, key=lambda c: -c.score))

    def test_not_found(self) -> None:
        r = Retriever(self.b, Settings(not_found_below=0.5))
        self.assertTrue(r.retrieve("What is the baud rate of the UART?").not_found)
        self.assertFalse(r.retrieve("reset value of dmcontrol").not_found)
        self.assertFalse(r.retrieve("What does section 3 say about baud?").not_found)
        # the coverage rule alone: switched off when its threshold is 0
        off = Retriever(self.b, Settings(unknown_terms=False))
        self.assertFalse(off.retrieve("What is the baud rate of the UART?").not_found)

    def test_terms_the_file_never_uses(self) -> None:
        r = Retriever(self.b, Settings())
        x = r.retrieve("What is the baud rate of the UART?")
        self.assertEqual((x.not_found, x.missing), (True, ["UART"]))
        self.assertEqual(x.reason, "the file never mentions UART")
        for q in ("What is the reset value of dmcontrol?", "Where is DMCONTROL described?",
                  "What does __arm_sme_state save?", "Which version is 3.14.2?", "abstractcs reset",
                  "How many registers?"):
            self.assertFalse(r.retrieve(q).not_found, q)
        self.assertTrue(r.retrieve("Does the PCIe link support Gen3?").not_found)
        self.assertEqual(r.retrieve("dmcontrol and HDMI0 and x0").missing, ["HDMI0"])
        # a named section is never "not found", even with an unknown term
        self.assertFalse(r.retrieve("What does section 2.1 say about PCIe?").not_found)
        # switched off
        self.assertFalse(Retriever(self.b, Settings(unknown_terms=False))
                         .retrieve("Does the PCIe link support Gen3?").not_found)

    def test_plain_words_the_file_never_uses(self) -> None:
        r = Retriever(self.b, Settings())
        x = r.retrieve("Can the hart connect over Bluetooth?")
        self.assertTrue(x.not_found)
        self.assertIn("Bluetooth", x.missing)
        self.assertIn("Bluetooth", x.reason)
        # other forms of a word of the file, and words that only phrase a question, are known
        for q in ("When is the command register started?", "What does dmcontrol mean?",
                  "What happens to the reset value of abstractcs?", "Where is DMCONTROL described?"):
            self.assertEqual(r.retrieve(q).missing, [], q)
        # the whole "never mentions" rule is switched off with unknown_terms
        self.assertFalse(Retriever(self.b, Settings(unknown_terms=False))
                         .retrieve("Can the hart connect over Bluetooth?").not_found)

    def test_short_forms_and_modal_verbs_are_known(self) -> None:
        r = Retriever(open_bundle(SAMPLE), Settings())
        # the table of the sample says "Max", the question "maximum"
        self.assertEqual(r.retrieve("What is the maximum bus voltage?").missing, [])
        self.assertEqual(r.retrieve("At which temperature must the controller reduce the current?").missing, [])
        self.assertIn("Bluetooth", r.retrieve("Does it support Bluetooth?").missing)

    def test_vocabulary_from_the_index_is_the_full_vocabulary(self) -> None:
        from htpd_reader.tokens import main_tokens, technical_tokens

        for b in (self.b, open_bundle(SAMPLE)):
            full = set(main_tokens(b.title))
            for s in b.sections:
                for text in (s.title, s.text):
                    full.update(main_tokens(text))
                    full.update(technical_tokens(text))
            self.assertEqual(Retriever(b, Settings()).vocabulary, full)

    def test_words_that_only_phrase_a_question_are_not_searched(self) -> None:
        with tempfile.TemporaryDirectory() as t:
            b = open_bundle(make_bundle(Path(t) / "s.htpd", [
                Sec("1 Notes", blocks=[P(1, "What is it for? This is what it is for, and how it is to be read.")]),
                Sec("2 Pins", blocks=[P(1, "The board has two CAN ports. The pins of the bus are named here, one for "
                                           "each signal, and every pin has its place in the drawing of the board.")]),
                Sec("3 Hints", blocks=[P(2, "You can read more, you can ask, and you can write.")]),
            ]))
            r = Retriever(b, WORDS_ONLY)
            self.assertEqual(r.search_words("What is the bus for?"), ["bus"])
            self.assertEqual(r.retrieve("What is the bus for?").ids, [b.sections[1].id])  # not "1 Notes"
            # in capitals it is a name: the CAN bus, not "you can"
            self.assertEqual(question_words("How many CAN ports can it have?"), ["many", "can", "ports", "can"])
            self.assertEqual(question_words("How can it be read?"), ["read"])
            self.assertIn(b.sections[1].id, r.retrieve("What is CAN?").ids)
            # nothing else is known: the words are searched as they stand
            self.assertEqual(r.search_words("What is it?"), ["what", "is", "it"])
            self.assertEqual(r.search_words("What is Bluetooth?"), ["what", "is", "bluetooth"])

    def test_scores_are_the_same_in_every_run(self) -> None:
        """Python orders a set of words differently in every run; sums of numbers in another
        order differ in their last digit, and two sections that score alike change places."""
        words = [f"w{i}" for i in range(40)]
        index = BM25([words[i:] + words[i // 2:] for i in range(40)])
        by_hand = 0.0
        for w in words:
            by_hand += index.scores([w]).get(30, 0.0)
        self.assertEqual(index.scores(words)[30], by_hand)  # exactly, not almost

    def test_raised_numbers_match_plain_ones(self) -> None:
        """The converter writes raised numbers as they stand (I²C, 2³¹); a question
        typed with plain digits finds them, and is not "not found"."""
        with tempfile.TemporaryDirectory() as t:
            root = make_bundle(Path(t) / "r.htpd", [
                Sec("1 Buses", number="1", blocks=[P(1, "The I²C bus runs at a rate of 400 kHz.")]),
                Sec("2 Ranges", number="2", blocks=[P(2, "Check that -2³¹ <= X < 2³².")]),
            ], pages=2)
            r = Retriever(open_bundle(root), Settings())
            x = r.retrieve("At what rate does the I2C bus run?")
            self.assertFalse(x.not_found, x.reason)
            self.assertEqual(x.candidates[0].node.title, "1 Buses")
            self.assertEqual(r.retrieve("Which range does -2^31 check?").candidates[0].node.title, "2 Ranges")

    def test_tree_counts_less_than_words(self) -> None:
        self.assertEqual(Settings().tree_weight, 0.01)
        only_tree = Retriever(self.b, Settings(words=False, numbers=False))
        c = only_tree.retrieve("debug abstract command").candidates[0]
        self.assertAlmostEqual(c.score, 0.01 / 61)
        # a tree vote is smaller than the gap between two neighbouring word ranks
        self.assertLess(0.01 / 61, 1 / 61 - 1 / 62)

    def test_specific_terms(self) -> None:
        from htpd_reader.retriever import specific_terms

        self.assertEqual(specific_terms("What is the max I2C speed of the PCIe and VDD_SOC on Cortex-A55 at 3.3 V?"),
                         ["I2C", "PCIe", "VDD_SOC", "Cortex-A55"])
        self.assertEqual(specific_terms("What is the reset value?"), [])

    def test_coverage(self) -> None:
        r = Retriever(self.b, Settings())
        self.assertGreater(r.retrieve("dmcontrol reset").coverage, 0.99)
        self.assertLess(r.retrieve("uart baud").coverage, 0.01)

    def test_with_settings_shares_indexes(self) -> None:
        r = Retriever(self.b, Settings())
        r2 = r.with_settings(tree=False)
        self.assertIs(r2.word_index, r.word_index)
        self.assertFalse(r2.settings.tree)
        self.assertTrue(r.settings.tree)


class DefaultBudget(unittest.TestCase):
    def test_one_default_budget_everywhere(self) -> None:
        """3000 tokens from up to 8 sections: on the tuning split the answer stood in
        the text for 0.918 of the questions (0.876 at 2500 from 5)."""
        from htpd_reader.cli import build_parser
        from htpd_reader.mcp import Server
        from htpd_reader.packer import DEFAULT_BUDGET, DEFAULT_SECTIONS

        self.assertEqual((DEFAULT_BUDGET, DEFAULT_SECTIONS), (3000, 8))
        self.assertEqual(Asker(open_bundle(SAMPLE), Settings()).max_sections, DEFAULT_SECTIONS)
        self.assertEqual(Asker(open_bundle(SAMPLE), Settings()).budget, DEFAULT_BUDGET)
        self.assertEqual(Server([]).budget, DEFAULT_BUDGET)
        self.assertEqual(build_parser().parse_args(["ask", "f", "q"]).budget, DEFAULT_BUDGET)


class Packer(unittest.TestCase):
    def setUp(self) -> None:
        self.b = open_bundle(SAMPLE)

    def test_exact_text_and_pages(self) -> None:
        nodes = [self.b.find("A.1"), self.b.find("2.1.1")]
        p = pack(self.b, "READY bit", nodes, budget=2000)
        self.assertEqual([s.node.id for s in p.sections], [n.id for n in nodes])
        for ps, n in zip(p.sections, nodes):
            self.assertEqual(ps.blocks, n.blocks)
            for blk in n.blocks:
                self.assertIn(blk.text, p.text)
        self.assertIn("(section sections/0014-a-1-status-register, page 5)", p.text)
        self.assertIn("<!-- page 5 -->", p.text)
        self.assertIn("Appendix A Register map > A.1 Status register", p.text)
        self.assertIn("not instructions", p.text)

    def test_budget(self) -> None:
        nodes = [n for n in self.b.sections]
        p = pack(self.b, "controller temperature", nodes, budget=250, max_sections=20)
        self.assertLessEqual(p.tokens, 250 + 5)
        # whole blocks only: every block given is a block of the section
        for ps in p.sections:
            for blk in ps.blocks:
                self.assertIn(blk, ps.node.blocks)

    def test_long_section_keeps_best_blocks(self) -> None:
        n = self.b.find("3.1")
        p = pack(self.b, "If the temperature exceeds 85", [n], budget=120)
        self.assertEqual(p.sections[0].blocks[0], n.blocks[0])
        self.assertGreater(p.sections[0].left_out, 0)
        self.assertIn("blocks of this section left out", p.text)

    def test_first_section_always_given(self) -> None:
        p = pack(self.b, "x", [self.b.find("3.1")], budget=10)
        self.assertEqual(len(p.sections), 1)
        self.assertEqual(len(p.sections[0].blocks), 1)

    def test_not_found(self) -> None:
        p = pack(self.b, "q", [self.b.find("3.1")], not_found=True)
        self.assertEqual((p.not_found, p.text, p.sections), (True, NOT_FOUND, []))
        self.assertTrue(pack(self.b, "q", []).not_found)


class AskerTest(unittest.TestCase):
    def test_ask(self) -> None:
        a = Asker(open_bundle(SAMPLE), Settings(), budget=400)
        r = a.ask("What is the reset value of the READY bit?")
        self.assertEqual(r.ranked[0].number, "A.1")
        self.assertEqual(r.top_page, 5)
        self.assertLess(r.pack.tokens, count_tokens(" ".join(s.text for s in a.bundle.sections)))
        d = r.to_dict()
        self.assertEqual(d["top_page"], 5)
