# all icons of an icon font, right private-use codes, on one page; then what the converter writes
import sys, mkpdf
from pathlib import Path
src, out = sys.argv[1], sys.argv[2]
f = mkpdf.Font(src, Path(src).stem)
chars = [chr(c) for c in sorted(f.cmap) if c > 0xE000][:1200]
page = [(0, 20, 30 + i % 40 * 42, 40 + i // 40 * 40, c) for i, c in enumerate(chars)]
mkpdf.build(out, [f], [page], (1740, 80 + (len(chars) // 40 + 1) * 40))
