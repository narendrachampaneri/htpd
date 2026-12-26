"""Tests of the training of the signs (model/signs_data.py, model/train_signs.py)."""

from __future__ import annotations

import base64
import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

try:
    import numpy as np

    from model import signs_data, train_signs
    from model.signs_data import Shape
except ModuleNotFoundError as missing:   # only the training needs numpy
    raise unittest.SkipTest(f"{missing.name} is not installed") from missing

ROOT = Path(__file__).resolve().parents[2]


def shape(code: str, shown: str = "", font: str = "F", sign: str = "", picture=None) -> Shape:
    return Shape(font, code, sign, np.zeros(576, np.uint8) if picture is None else picture, shown)


def bars(*places: tuple[int, int, int, int]) -> np.ndarray:
    picture = np.zeros((24, 24), np.uint8)
    for top, bottom, left, right in places:
        picture[top:bottom, left:right] = 255
    return picture.ravel()


class Examples(unittest.TestCase):
    def named(self, page: str, text: str) -> dict[str, str]:
        """What the characters of a page show, by their code."""
        codes = sorted(set(page))
        shapes = [shape("" if c == "?" else c) for c in codes]
        named = signs_data.name_shapes(shapes, [[codes.index(c) for c in page]], text)
        return {s.code: s.shown for s in named}

    def test_a_picture_is_named_by_the_text_around_it(self) -> None:
        text = "a mean of 12.5 \u00b1 0.3 mm was measured with a thermometer at 20 \u00b0C in all rooms"
        shown = self.named("ameanof12.560.3mmwasmeasuredwithathermometerat20?Cinallrooms", text)
        self.assertEqual(shown["6"], "\u00b1")   # the PDF says 6
        self.assertEqual(shown[""], "\u00b0")    # it says nothing
        self.assertEqual(shown["u"], "u")

    def test_a_picture_that_shows_two_characters_has_no_name(self) -> None:
        text = "a mean of 12.5 \u00b1 0.3 mm was measured, and a mean of 13.5 \u2265 0.3 mm was found"
        shown = self.named("ameanof12.560.3mmwasmeasured,andameanof13.560.3mmwasfound", text)
        self.assertEqual(shown["6"], "")

    def test_a_ligature_and_the_form_of_a_dash_do_not_matter_around_a_sign(self) -> None:
        text = "the find\u2010ings of 12 \u00b1 3 are final \u2013 or not"
        self.assertEqual(self.named("the\ufb01nd-ingsof1263are\ufb01nal-ornot", text)["6"], "\u00b1")

    def test_the_source_of_a_formula_is_no_text(self) -> None:
        root = signs_data.ElementTree.fromstring("<p>if <f><tex-math>\\alpha</tex-math><m>\u03b1</m></f> grows</p>")
        self.assertEqual(signs_data.text_of(root), "if \u03b1 grows")

    def test_nothing_is_learned_from_the_test_articles_of_the_bench(self) -> None:
        learn, check = signs_data.articles("learn"), signs_data.articles("check")
        rows = (ROOT / "tests" / "bench" / "articles.list").read_text(encoding="utf-8").splitlines()
        test = {row.split()[0].split(".")[0] for row in rows if row[:1] != "#" and row.split()[1:2] == ["test"]}
        self.assertGreater(min(len(learn), len(check), len(test)), 50)
        self.assertFalse({name.split(".")[0] for name in learn + check} & test)
        self.assertEqual(len(set(learn + check)), len(learn) + len(check))

    def test_one_font_gives_few_pictures_of_a_character(self) -> None:
        many = [shape("a", "a", font=f"ABCDE{tag}+Times") for tag in "FGHIJKLMNO"]
        other = [shape("a", "a", font="Arial")]
        x, _y, _classes = train_signs.examples([(many + other, "a")], [])
        self.assertEqual(len(x), train_signs.PER_FONT + 1)

    def test_a_printed_character_that_no_article_has_is_left_out(self) -> None:
        # There are hundreds of them, and with each one the network doubts the signs that look like it more.
        font = [shape(c, c) for c in "\u2264\u2262\u2a7d\u2603"]
        x, _y, _classes = train_signs.examples([([], "a \u2262 b")], [font])
        self.assertEqual(len(x), 3)   # not the snowman: <= may be written (in both its forms), and an article has the other one

    def test_letters_that_look_like_a_greek_one_are_not_printed(self) -> None:
        # The network would learn that the picture of a kappa is a kappa one time and something else the next.
        self.assertIn("\u03ba", signs_data.PRINTED)
        self.assertFalse(set("\u043a\u0138\u0413\u041f\u0424\u0444") & set(signs_data.PRINTED))

    def test_signs_of_formulas_are_learned_when_the_first_network_does_not_object(self) -> None:
        class First:
            classes = ["\u2264", "x", ""]

            @staticmethod
            def likely(pictures):
                return np.array([[0.4, 0.1, 0.5] if p.any() else [0.1, 0.8, 0.1] for p in pictures])

        good, bad = shape("\u2264", picture=bars((3, 9, 3, 9))), shape("\u2264")
        x, _y, _classes = train_signs.examples([([good, bad], "a \u2264 b")], [], First())
        self.assertEqual([p.any() for p in x], [True])
        x, _y, _classes = train_signs.examples([([good], "a b")], [], First())   # the article has no such sign
        self.assertEqual(len(x), 0)


class Training(unittest.TestCase):
    def test_without_the_articles_nothing_is_learned(self) -> None:
        with (tempfile.TemporaryDirectory() as folder, mock.patch.object(signs_data, "fetch"),
              mock.patch.object(signs_data, "articles", return_value=["PMC1.1", "PMC2.1"])):
            with self.assertRaisesRegex(SystemExit, "0 of 2 articles"):
                signs_data.read_articles("learn", Path(folder))

    def test_a_missing_library_is_noticed_before_the_download(self) -> None:
        with (mock.patch.dict(sys.modules, {"reportlab": None}),
              mock.patch.object(train_signs, "read_articles", side_effect=AssertionError("downloaded"))):
            with self.assertRaises(ImportError):
                train_signs.main(["--fonts", "."])


class Network(unittest.TestCase):
    def test_the_slopes_are_those_of_the_loss(self) -> None:
        rng = np.random.default_rng(1)
        net = train_signs.Net(["a", "b", ""], rng)
        net.layers = [[w.astype(float) for w in layer] for layer in net.layers]
        x, wanted, weight = rng.random((4, 576)), np.eye(3)[[0, 1, 2, 0]], np.array([1.0, 2.0, 0.5, 1.0])
        loss = lambda: -(np.log((net.forward(x)[-1] * wanted).sum(axis=1)) * weight).sum() / 4
        slopes = net.slopes(x, wanted, weight)
        for k, values in enumerate(w for layer in net.layers for w in layer):
            place = np.unravel_index(np.abs(slopes[k]).argmax(), values.shape)
            values[place] += 1e-5
            more = loss()
            values[place] -= 2e-5
            less = loss()
            values[place] += 1e-5
            self.assertAlmostEqual((more - less) / 2e-5, slopes[k][place], places=5, msg=f"layer {k // 2}")

    def test_it_learns_to_tell_signs_apart(self) -> None:
        minus, equals, plus = bars((13, 14, 4, 14)), bars((11, 12, 4, 14), (15, 16, 4, 14)), bars((13, 14, 4, 14), (8, 19, 9, 10))
        answers = np.arange(1280) % 3
        net = train_signs.train(np.array([minus, equals, plus])[answers], answers, ["\u2212", "=", "+"], rounds=6)
        rng = np.random.default_rng(2)
        for number, picture in enumerate((minus, equals, plus)):
            others = [train_signs.changed(picture.reshape(1, 24, 24).astype(np.float32) / 255, rng) for _ in range(50)]
            right = net.likely(np.concatenate(others).reshape(50, 576) * 255).argmax(axis=1) == number
            self.assertGreater(right.mean(), 0.95)

    def test_the_converter_gets_the_same_weights(self) -> None:
        net = train_signs.Net(["=", '"', "\\", ""], np.random.default_rng(3))
        code = train_signs.exported(net)
        text = "".join(re.findall(r'^    "([A-Za-z0-9+/=]+)",$', code, re.MULTILINE))
        stored = np.frombuffer(base64.b64decode(text), np.int8)
        scales = re.findall(r"^    \{(\d+), (\d+), (\S+)f, (\S+)f\},$", code, re.MULTILINE)
        begin = 0
        for (weights, added), (inputs, outputs, scale, last_scale) in zip(net.layers, scales, strict=True):
            self.assertEqual(weights.shape, (int(inputs), int(outputs)))
            for part, step in ((weights, float(scale)), (added, float(last_scale))):
                read = stored[begin:begin + part.size].reshape(part.shape) * step
                self.assertLessEqual(np.abs(read - part).max(), step * 0.501)
                begin += part.size
        self.assertIn('kCharacters =\n    U"=\\"\\\\";', code)

    def test_the_check_counts_what_the_converter_makes_of_the_signs(self) -> None:
        shapes = [shape("6", "\u00b1", sign="\u00b1"), shape("6", "\u00b1"), shape("", "\u2264", sign="\u2265"),
                  shape("", "k"), shape("7", "7", sign="\u00b1"), shape("7", "7"), shape("8", "")]
        text = [(shapes + [shape(chr(c), "\u00b1", font="Text", sign="\u00b1") for c in range(65, 90)], "")]
        self.assertEqual([line.split() for line in train_signs.check(text).split("\n")],
                         [["no", "code", "WRONG", "SIGN", "1"], ["no", "code,", "no", "sign", "left", "1"],
                          ["right", "code", "WRONG", "SIGN", "1"], ["right", "code", "left", "1"],
                          ["wrong", "code", "left", "1"], ["wrong", "code", "right", "sign", "1"]])

    def test_a_private_code_counts_as_no_code(self) -> None:
        shapes = [shape(chr(0xF041 + i), "\u00b1", sign="\u00b1") for i in range(25)]
        self.assertEqual(train_signs.check([(shapes, "")]).split(), ["no", "code", "right", "sign", "25"])


if __name__ == "__main__":
    unittest.main()
