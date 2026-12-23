"""Tests of how the reader reads the tables of FORMAT.md 4.2 and 4.6: merged
cells, names of columns over two rows, a table joined over pages."""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from htpd_reader import open_bundle
from htpd_reader.answer import answer, pieces
from htpd_reader.ask import Asker
from htpd_reader.bundle import Block, cell_span
from htpd_reader.rerank import FEATURES, Features
from htpd_reader.retriever import Retriever, Settings

from .bundlegen import P, Sec, T, make_bundle

CLOCKS = "\n".join([
    "Name [=] | Source [=] | Rates (MHz) [>] |  | Remark [=]",
    " |  | Max | Min | ",
    "core_clk [=] | External | 100 | 10 | system clock of the fast part",
    " | Crystal | 80 | 20 | system clock of the slow part",
    "bus_clk | External | 50 | 5 | clock of the bus",
])
JOINED = "\n".join(["Bit | Name | Meaning", "0 | READY | ready to start", "<!-- page 5 -->",
                    "1 | FAULT | an error was found", "<!-- page 6 -->", "2 | BUSY | a job runs"])


class Tables(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.b = open_bundle(make_bundle(Path(self._tmp.name) / "t.htpd", [
            Sec("1 Clocks", 1, [T(2, CLOCKS)]),
            Sec("2 Status", 1, [T(4, JOINED), P(6, "The status is read by the host.")]),
            Sec("3 Other", 1, [P(7, "Nothing of the kind stands here.")]),
        ]))

    def test_marks_of_a_merged_cell(self) -> None:
        self.assertEqual(cell_span("Rates (MHz) [>]"), ("Rates (MHz)", 1, 0))
        self.assertEqual(cell_span("Name [=]"), ("Name", 0, 1))
        self.assertEqual(cell_span("All [>>] [===]"), ("All", 2, 3))
        for plain in ("a", "", "x[3]", "[31:0]", "a [>] b", "[ ]"):  # no mark at the end: the cell as it stands
            self.assertEqual(cell_span(plain), (plain, 0, 0))

    def test_a_row_knows_the_merged_cells_it_lies_under(self) -> None:
        rows = Block("table", CLOCKS, 2, 0).table_rows()
        self.assertEqual([r.over for r in rows], ["", "Name | Source | Remark", "", "core_clk", ""])
        self.assertEqual("\n".join(r.text for r in rows), CLOCKS)  # the text itself stays exact

    def test_the_names_of_the_columns_can_be_two_rows(self) -> None:
        self.assertEqual([r.is_header for r in Block("table", CLOCKS, 2, 0).table_rows()], [True, True, False, False, False])
        one = Block("table", "Part | Net | Pin\nSupply [=] | VDD | 1\n | VSS | 2", 1, 0)
        self.assertEqual([r.is_header for r in one.table_rows()], [True, False, False])
        # a merged cell at the top without names of its own below it is no second row of names
        data = Block("table", "31:0 | Reserved [>] | \n32 | A | \n33 | C | D", 1, 0)
        self.assertEqual([r.is_header for r in data.table_rows()], [True, False, False])
        self.assertEqual([r.is_header for r in Block("table", "a | b | c", 1, 0).table_rows()], [False])

    def test_the_answer_finds_a_row_by_its_merged_cell(self) -> None:
        a = answer(Asker(self.b, Settings()), "What is the max of core_clk from the crystal?")
        self.assertEqual(a.lines[0].text, " | Crystal | 80 | 20 | system clock of the slow part")
        self.assertIn("(merged cells above: core_clk)", a.text())
        self.assertIn("  Name [=] | Source [=] | Rates (MHz) [>] |  | Remark [=]\n   |  | Max | Min | \n", a.text())
        self.assertEqual(a.lines[0].to_dict()["over"], "core_clk")

    def test_the_re_ranker_sees_the_merged_cell_in_the_row(self) -> None:
        r = Retriever(self.b, Settings(rerank=False))
        q = "max of core_clk crystal"
        cands = r.retrieve(q).candidates
        first = next(i for i, c in enumerate(cands) if c.node.title == "1 Clocks")
        row = dict(zip(FEATURES, Features(r).of(q, cands)[first]))
        self.assertAlmostEqual(row["line_cover"], 1.0)  # "max" is in the second row of names, "core_clk" in the row above
        self.assertAlmostEqual(row["table_line"], 1.0)

    def test_page_marks_in_a_joined_table_are_no_rows(self) -> None:
        s = self.b.sections[1]
        self.assertEqual(len(s.blocks[0].rows()), 4)
        got = {ln.text: ln.page for ln in pieces(s) if ln.kind == "row"}
        self.assertEqual(got, {"Bit | Name | Meaning": 4, "0 | READY | ready to start": 4,
                               "1 | FAULT | an error was found": 5, "2 | BUSY | a job runs": 6})
        self.assertEqual(s.pages, [4, 5, 6])
        self.assertNotIn("page", s.text)  # the words of the file only
        self.assertIn("<!-- page 5 -->", s.blocks[0].text)  # the block itself stays as written
        a = answer(Asker(self.b, Settings()), "What does FAULT mean?")
        self.assertEqual((a.lines[0].text, a.lines[0].page), ("1 | FAULT | an error was found", 5))


if __name__ == "__main__":
    unittest.main()
