#!/usr/bin/env python3
"""Draws docs/assets/demo.svg, the picture of the README: a terminal with real commands and their real output.

    python3 docs/assets/make_demo.py manual.pdf "question" ["question" ...]

It runs build/htpd. The lines are only wrapped to the width of the picture. An answer is shown up to its first passages
(LINES); "..." stands for the rest.
"""

from __future__ import annotations

import subprocess
import sys
import textwrap
from html import escape
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COLUMNS, LINES = 92, 5                                 # of the picture; of one answer
SIZE, STEP, WIDE, LEFT, TOP = 14, 21, 8.43, 24, 66     # letter size, line height, letter width, the first letter
COLOURS = dict(back="#0f172a", bar="#1e293b", text="#cbd5e1", command="#f8fafc", prompt="#60a5fa", place="#5eead4", dim="#94a3b8")


def shown(pdf: Path, question: str) -> list[tuple[str, str]]:
    """(colour, line) for one command and its output."""
    out = subprocess.run([ROOT / "build" / "htpd", "ask", pdf, question], capture_output=True, text=True, check=True).stdout
    lines = [("command", f'htpd ask {pdf.name} "{question}"')]
    text = 0
    for line in out.split("\n")[2:]:                   # without the name of the file and the empty line below it
        if line.startswith("["):
            if text >= LINES - 1:
                break
            lines += ([("text", "")] if text else []) + [("place", line)]
            continue
        for part in textwrap.wrap(line, COLUMNS, subsequent_indent="  " if line.startswith("•") else "") if line else []:
            if text < LINES:
                lines.append(("text", part))
            text += 1
    return lines + [("dim", "..."), ("text", "")]


def draw(lines: list[tuple[str, str]]) -> str:
    width, height = round(2 * LEFT + COLUMNS * WIDE), TOP + STEP * len(lines)
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {height}" role="img" '
           'aria-label="htpd ask prints the lines of a PDF that answer a question, with their pages">',
           f'<rect width="{width}" height="{height}" rx="10" fill="{COLOURS["back"]}"/>',
           f'<path d="M0 38V10A10 10 0 0 1 10 0H{width - 10}A10 10 0 0 1 {width} 10V38Z" fill="{COLOURS["bar"]}"/>']
    out += [f'<circle cx="{22 + 20 * i}" cy="19" r="6" fill="{c}"/>' for i, c in enumerate(("#ed6a5e", "#f5bf4f", "#62c554"))]
    out.append(f'<g font-family="ui-monospace,SFMono-Regular,Menlo,Consolas,\'DejaVu Sans Mono\',monospace" font-size="{SIZE}">')
    for i, (colour, line) in enumerate(lines):
        x, y = LEFT, TOP + STEP * i
        if colour == "command":
            out.append(f'<text x="{LEFT}" y="{y}" fill="{COLOURS["prompt"]}">$</text>')
            x += round(2 * WIDE)
        if line:
            out.append(f'<text x="{x}" y="{y}" fill="{COLOURS[colour]}" xml:space="preserve">{escape(line)}</text>')
    return "\n".join([*out, "</g>", "</svg>", ""])


def main() -> None:
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    pdf = Path(sys.argv[1])
    lines = [line for question in sys.argv[2:] for line in shown(pdf, question)]
    while not lines[-1][1]:
        lines.pop()
    (Path(__file__).parent / "demo.svg").write_text(draw(lines), encoding="utf-8")


if __name__ == "__main__":
    main()
