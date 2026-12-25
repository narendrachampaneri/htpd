"""Tests of the training of the search network (model/search). Those that need numpy or PyTorch are skipped without them."""

from __future__ import annotations

import importlib.util
import json
import struct
import tempfile
import unittest
from pathlib import Path

from htpd_reader import open_bundle
from htpd_reader.tokens import count_tokens

from model.search import evaluate
from model.search.passages import cut, pieces
from model.search.word_pieces import WordPieces
from model.search.word_search import WordSearch, stems

ROOT = Path(__file__).resolve().parents[2]
SAMPLE = ROOT / "examples" / "single-file" / "sample.htpd"
NUMPY = importlib.util.find_spec("numpy") is not None
TORCH = importlib.util.find_spec("torch") is not None


class Block:
    def __init__(self, text: str, kind: str = "paragraph", page: int = 1) -> None:
        self.text, self.kind, self.page = text, kind, page


class Bundle:
    """One section with these blocks."""

    def __init__(self, *blocks: Block) -> None:
        self.sections = [type("Section", (), {"id": "s1", "blocks": list(blocks)})()]

    def path_titles(self, section) -> list[str]:
        return ["2 Supply", "2.1 Limits"]


class Passages(unittest.TestCase):
    def test_short_lines_stand_together_until_the_passage_is_full(self):
        words = " ".join(["word"] * 30)
        got = cut(Bundle(Block(words), Block(words), Block(words)))
        self.assertEqual([p.text for p in got], [f"{words}\n{words}", words])

    def test_a_line_that_ends_with_a_colon_keeps_the_next_one(self):
        long = " ".join(["word"] * 69)
        self.assertEqual(len(cut(Bundle(Block("It holds:"), Block(long)))), 1)
        self.assertEqual(len(cut(Bundle(Block("It holds."), Block(long)))), 2)

    def test_a_long_paragraph_is_cut_between_sentences_only(self):
        sentence = "The bus" + " runs" * 38 + "."
        one = "It" + " runs" * 90 + "."
        self.assertEqual([p.text for p in cut(Bundle(Block(f"{sentence} {sentence} {one}")))], [sentence, sentence, one])

    def test_a_piece_of_a_table_knows_the_names_of_its_columns(self):
        rows = [f"P{i} | Washer number {i} | 246 | 7.85" for i in range(20)]
        got = cut(Bundle(Block("\n".join(["Part | Name | Size | Weight", *rows]), "table", 7)))
        self.assertGreater(len(got), 1)
        self.assertEqual("\n".join(p.text for p in got), "\n".join(rows))
        self.assertTrue(all(p.head == "Part | Name | Size | Weight" and p.page == 7 for p in got))
        self.assertTrue(got[0].for_network().startswith("2.1 Limits. Part | Name | Size | Weight P0 | Washer"))

    def test_the_page_of_a_passage_is_the_page_of_its_first_line(self):
        self.assertEqual([p.page for p in cut(Bundle(Block("One.", page=3), Block("Two.", page=4)))], [3])

    def test_no_word_of_a_real_document_is_lost(self):
        bundle = open_bundle(str(SAMPLE))
        text = " ".join(b.text for s in bundle.sections for b in s.blocks if b.kind != "figure").split()
        got = " ".join((p.head + " " if p.head else "") + p.text for p in cut(bundle)).split()
        self.assertLessEqual(set(text), set(got))
        self.assertGreaterEqual(len(got), len(text))

    def test_pieces(self):
        self.assertEqual(pieces(["a b", "c", "d e f"], 3, "+"), ["a b+c", "d e f"])
        self.assertEqual(pieces([], 3, "+"), [])


class Words(unittest.TestCase):
    known = ["[UNK]", "volt", "##age", "85", "°", "c", "hot", ".", "a", "##b"]

    def test_the_longest_known_piece_comes_first(self):
        w = WordPieces(self.known, 0)
        self.assertEqual([self.known[i] for i in w.cut("Voltage: 85 °C. HÓT")], ["volt", "##age", "[UNK]", "85", "[UNK]", ".", "hot"])

    def test_an_unknown_word_is_left_out_by_the_finder(self):
        self.assertEqual(WordPieces(self.known, None).cut("zebra hot zebra"), [6])

    def test_word_search_finds_another_form_of_the_word(self):
        search = WordSearch([stems("The board is started by the button."), stems("The clock runs at 32 kHz.")])
        self.assertEqual(search.rank(stems("How do I start the board?"))[0], 0)
        self.assertEqual(search.rank(stems("zebra")), [])


class Measuring(unittest.TestCase):
    questions = [dict(doc="d", q="1", a="85 °C", answerable=True, style="expert"),
                 dict(doc="d", q="2", a="one half", a2="other half", answerable=True, style="two-part"),
                 dict(doc="e", q="3", a="", answerable=False, style="everyday")]

    def measure(self, answers: dict[str, dict]) -> dict:
        return evaluate.measure(self.questions, Path("."), 700, lambda file, asked, tokens: [answers[q] for q in asked])

    def test_all_words_of_the_answer_must_be_there(self):
        full = {"1": dict(parts=["Up to 85  °C."], unsure=False), "2": dict(parts=["the one half", "and the other half"], unsure=False),
                "3": dict(parts=["something"], unsure=True)}
        got = self.measure(full)
        self.assertEqual((got["answer in the text"], got["answer in the first part"], got["unsure, rightly"]), (1, 0.5, 1))
        self.assertEqual((got["questions"], got["without an answer"], got["documents"]), (2, 1, 2))
        half = dict(full, **{"2": dict(parts=["the one half"], unsure=True)})
        got = self.measure(half)
        self.assertEqual((got["answer in the text"], got["unsure, wrongly"], got["answer in the text, two-part"]), (0.5, 0.5, 0))

    def test_the_questions_of_the_project_have_another_form(self):
        with tempfile.TemporaryDirectory() as folder:
            one, two = Path(folder) / "1.jsonl", Path(folder) / "2.jsonl"
            one.write_text(json.dumps(self.questions[1]) + "\n")
            two.write_text("\n".join(map(json.dumps, [dict(bundle="d", kind=1, question="1", answer="85 °C"), dict(bundle="d", kind=4, question="3", answer=""),
                                                      dict(bundle="d", kind=3, question="2", answer=["one half", "other half"])])) + "\n")
            got = evaluate.read([one, two])
        self.assertEqual(got, [self.questions[1], dict(doc="d", q="1", a="85 °C", answerable=True), dict(doc="d", q="3", a="", answerable=False),
                               dict(doc="d", q="2", a="one half", a2="other half", answerable=True)])

    def test_the_usual_way_hands_out_pieces_up_to_the_limit(self):
        got = evaluate.chunks(SAMPLE, ["When is the charging current reduced?"], 250, size=100)[0]
        self.assertIn("If the temperature exceeds 85 °C", "\n".join(got["parts"]))
        self.assertGreater(len(got["parts"]), 1)
        self.assertLessEqual(count_tokens("\n".join(got["parts"])), 250)

    def test_the_numbers_go_into_the_pages_by_program(self):
        def result(system, limit, share, **more):
            return {"system": system, "limit": limit, "answer in the text": share, "answer in the text, everyday": share / 2, **more}
        first = [result("chunks", 300, 0.3851, size=100), result("ask", 700, 0.7), result("ask", 300, 0.5996)]
        with tempfile.TemporaryDirectory() as folder:
            page, kept = Path(folder) / "page.md", Path(folder) / "results.json"
            page.write_text("before\n<!-- numbers: hidden, answer in the text -->\nold\n<!-- numbers: end -->\nafter\n")
            evaluate.keep("hidden", first, kept, [page])
            evaluate.keep("hidden", [result("ask", 300, 0.61)], kept, [page])     # measured again: takes the place of the old one
            self.assertEqual(page.read_text(), """before
<!-- numbers: hidden, answer in the text -->
| What the AI gets, at most | 300 tokens | 700 tokens |
|---|---:|---:|
| **`htpd ask`** | **61.0 %** | **70.0 %** |
| Pieces of 100 words, found by their words (BM25) | 38.5 % | - |
<!-- numbers: end -->
after
""")
            page.write_text("<!-- numbers: hidden, answer in the text, everyday -->\n<!-- numbers: end -->\n")
            evaluate.keep("hidden", [], kept, [page])
            self.assertIn("| **`htpd ask`** | **30.5 %** | **35.0 %** |", page.read_text())
            page.write_text("<!-- numbers: other, answer in the text -->\n<!-- numbers: end -->\n")
            with self.assertRaises(SystemExit):
                evaluate.keep("hidden", [], kept, [page])       # a table without numbers

    def test_the_short_table_has_the_best_size_of_each_other_way(self):
        def result(system, limit, share, size=0):
            return {"system": system, "limit": limit, "size": size, "answer in the text": share}
        results = [result("ask", 300, 0.6), result("ask", 700, 0.7), result("reader", 300, 0.2), result("reader", 700, 0.3)]
        for size, one, two in ((50, 0.41, 0.5), (100, 0.4, 0.55), (500, 0.1, 0.52)):
            results += [result("chunks", 300, one, size), result("chunks", 700, two, size)]
        with tempfile.TemporaryDirectory() as folder:
            page = Path(folder) / "page.md"
            page.write_text("<!-- numbers, short: hidden, answer in the text -->\n<!-- numbers: end -->\n")
            evaluate.keep("hidden", results, Path(folder) / "results.json", [page])
            self.assertEqual(page.read_text().split("\n")[3:-1], ["| **`htpd ask`** | **60.0 %** | **70.0 %** |",
                             "| Pieces of 100 words, found by their words (BM25) | 40.0 % | 55.0 % |", "<!-- numbers: end -->"])


@unittest.skipUnless(NUMPY and TORCH, "needs numpy and PyTorch")
class Network(unittest.TestCase):
    def setUp(self):
        import torch
        from model.search.network import Judge

        torch.manual_seed(1)
        torch.set_num_threads(1)
        self.judge = Judge(layers=1, width=16, heads=2, inner=24, words=110, places=256).eval()

    def test_the_other_passages_do_not_change_a_score(self):
        from model.search.network import batch

        alone = self.judge(*batch([([5, 6], [7, 8, 9])]))[0].item()
        together = self.judge(*batch([([5, 6], [7, 8, 9]), ([5, 6], [7] * 100)]))[0].item()
        self.assertAlmostEqual(alone, together, places=5)

    def test_long_texts_are_cut_to_what_the_program_reads(self):
        from model.search.network import MOST, batch

        words, parts, mask = batch([([5] * 90, [7] * 900)])
        self.assertEqual(words.shape[1], MOST)
        self.assertEqual(int((parts == 0).sum()), 42)    # [CLS], 40 pieces of the question, [SEP]

    def test_the_right_passage_and_the_order_of_the_teacher_give_the_smallest_loss(self):
        import torch
        from model.search.train_judge import loss_of

        teacher = torch.tensor([2.0, 0.0, -3.0])
        good, bad = (loss_of(torch.tensor(s), teacher, 1).item() for s in ([2.0, 0.0, -3.0], [-3.0, 0.0, 2.0]))
        self.assertLess(good, bad)

    def test_a_judge_learns_from_a_few_examples(self):
        from model.search.train_judge import train

        class Letters:
            def cut(self, text):
                return [ord(c) - 96 for c in text]

        examples = [dict(q="a", texts=["b", "c", "d", "e"], scores=[3.0, -3.0, -3.0, -3.0], right=1) for _ in range(8)]
        judge = train(self.judge, examples, Letters(), speed=1e-2, rounds=30, questions=4, passages=4)
        from model.search.network import batch
        scores = judge(*batch([([1], [i]) for i in (2, 3, 4, 5)])).tolist()
        self.assertEqual(max(range(4), key=scores.__getitem__), 0)

    def test_everyday_questions_are_seen_more_often_than_key_words(self):
        from unittest import mock

        from model.search import train_judge

        class Seen:
            """The word pieces of a question are its letter: what the network reads says how often a question came."""
            def cut(self, text):
                return [ord(c) - 96 for c in text]

        examples = [dict(q=q, texts=["b", "c", "d"], scores=[3.0, -3.0, -3.0], right=1, style=style) for q, style in
                    [("e", "everyday")] * 20 + [("k", "keywords")] * 20]
        times = {5: 0, 11: 0}

        def counted(pairs):
            for asked, _ in pairs[::3]:
                times[asked[0]] += 1
            return batch(pairs)

        from model.search.network import batch
        with mock.patch.object(train_judge, "batch", counted):
            train_judge.train(self.judge, examples, Seen(), speed=1e-4, rounds=10, questions=4, passages=3)
        self.assertAlmostEqual(times[5] / times[11], 1.4 / 0.5, delta=0.6)

    def test_a_training_that_was_stopped_goes_on_with_the_same_result(self):
        import copy

        import torch
        from model.search import train_judge

        class Letters:
            def cut(self, text):
                return [ord(c) - 96 for c in text]

        class Stop(Exception):
            pass

        def examples():
            return [dict(q=q, texts=["b", "c", "d"], scores=[3.0, -3.0, -1.0], right=1) for q in "aefghijklm"]

        def run(judge, part=None, stop_after=None):
            calls = 0

            def loss_of(*a, plain=train_judge.loss_of):
                nonlocal calls
                calls += 1
                if stop_after and calls > stop_after * 4:
                    raise Stop
                return plain(*a)

            from unittest import mock
            with mock.patch.object(train_judge, "loss_of", loss_of):
                return train_judge.train(judge, examples(), Letters(), speed=1e-3, rounds=4, questions=4, passages=3, part=part, save_every=3)

        whole = run(copy.deepcopy(self.judge))
        with tempfile.TemporaryDirectory() as folder:
            part = Path(folder) / "judge.pt.part"
            with self.assertRaises(Stop):
                run(copy.deepcopy(self.judge), part, stop_after=7)
            again = run(copy.deepcopy(self.judge), part)
        for name, weights in whole.state_dict().items():
            self.assertTrue(torch.equal(weights, again.state_dict()[name]), name)

    def test_a_judge_keeps_a_share_of_the_network_it_started_from(self):
        import torch
        from model.search.network import Judge

        before = {name: w.clone() for name, w in self.judge.state_dict().items()}
        start = Judge(**self.judge.sizes)
        mixed = self.judge.with_share_of(start, 0.25)
        for name, w in mixed.state_dict().items():
            self.assertTrue(torch.allclose(w, 0.75 * before[name] + 0.25 * start.state_dict()[name], atol=1e-7), name)
            self.assertTrue(torch.equal(self.judge.state_dict()[name], before[name]), name)

    def test_the_packed_file_holds_the_numbers(self):
        import numpy as np
        from model.search.pack import File, add_judge

        file = File()
        head = add_judge(file, "judge1", self.judge)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "x.bin"
            file.write(path, dict(format=1, judges=[head]))
            data = path.read_bytes()
        self.assertEqual(data[:8], b"HTPDNN1\n")
        length = struct.unpack("<I", data[8:12])[0]
        head = json.loads(data[12:12 + length])
        start = -(-(12 + length) // 64) * 64
        table = {t["name"]: t for t in head["tensors"]}

        def read(name, kind):
            t = table[name]
            self.assertEqual(t["at"] % 64, 0)
            return np.frombuffer(data, kind, int(np.prod(t["shape"])), start + t["at"]).reshape(t["shape"])

        small = read("judge1.0.q", np.int8) * read("judge1.0.q.step", np.float32)[:, None]
        exact = self.judge.layers[0].q.weight.detach().numpy()
        self.assertLess(np.abs(small - exact).max(), np.abs(exact).max() / 250)
        self.assertTrue(np.array_equal(read("judge1.out.b", np.float32), self.judge.out.bias.detach().numpy()))


@unittest.skipUnless(NUMPY, "needs numpy")
class Candidates(unittest.TestCase):
    def test_a_passage_found_by_words_and_by_meaning_comes_first(self):
        import numpy as np
        from model.search.candidates import Document, Finder

        finder = Finder.__new__(Finder)
        finder.pieces = WordPieces({"temperature": 0, "hot": 1, "bus": 2}, None)
        finder.table = np.array([[1, 0], [0.9, 0.1], [0, 1]], np.float32)
        document = Document(SAMPLE, finder)
        found = [document.passages[i].text for i in document.candidates("How hot may the controller get?")]
        self.assertTrue(any("temperature" in t for t in found[:3]), found[:3])

    def test_the_neighbours_of_a_good_candidate_are_candidates_too(self):
        """The same cases as in tests/test_ask.cpp."""
        from model.search.candidates import with_neighbours

        for score, order in (({1: 10, 4: 8}, [1, 4, 0, 2]), ({4: 8, 1: 7, 2: 6}, [4, 1, 2, 0, 3]), ({2: 5, 4: 5, 0: 5}, [2, 4, 0, 1, 3]), ({}, [])):
            self.assertEqual(with_neighbours(score, ["A", "A", "A", "A", "B"]), order)

    @unittest.skipUnless(TORCH and importlib.util.find_spec("transformers"), "needs PyTorch and transformers")
    def test_a_question_without_numbers_of_passages_takes_those_that_hold_the_answer(self):
        from model.search.label import choose

        class Known:
            texts = ["nothing", "up to 85 °C", "the fuse has 5 A", "also 85 °C", "again 85 °C"]
            passages = texts

            def candidates(self, question):
                return [3, 0, 4, 2, 1]

        question = dict(doc="d", q="how hot?", a="85 °C", answerable=True)
        picked, right = choose(question, Known())
        self.assertEqual((picked[:right], sorted(picked)), ([3, 4], [0, 1, 2, 3, 4]))
        picked, right = choose(dict(question, p=[1]), Known())      # known, and the answer is too short to tell another one
        self.assertEqual(picked[:right], [1])


if __name__ == "__main__":
    unittest.main()
