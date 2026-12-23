import sys, mkpdf
from pathlib import Path
out = Path(sys.argv[1]); out.mkdir(exist_ok=True, parents=True)
for p in map(Path, sys.argv[2:]):
    f = mkpdf.Font(p, p.stem.replace('-', ''))
    chars = [c for c in sorted(f.cmap) if c > 0x20 and c not in (0xA0, 0xAD) and c < 0xFFFF][:1500]
    page = [(0, 20, 30 + i % 20 * 42, 40 + i // 20 * 40, chr(c)) for i, c in enumerate(chars)]
    mkpdf.build(out / (p.stem + '.pdf'), [f], [page], (900, 80 + (len(chars) // 20 + 1) * 40))
