# a not-equal sign whose code in the PDF is "=" + U+0338 (two characters for one glyph), and other glyphs that stand for two characters
import mkpdf, sys
M = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
names = {'≠': '=\u0338', '≰': '≤\u0338', '∉': '∈\u0338', '℃': '°C', '∬': '∫∫', '…': '...', '≔': ':=', '⩽': '≤'}
tx = mkpdf.Font('/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf', 'QWERTZ+Text')
ma = mkpdf.Font(M, 'QWERTY+Math', lambda g, u: names.get(u, u))
page = []
for k, c in enumerate(c for c in names):
    page += [(0, 12, 60, 760 - 24 * k, 'value a'), (1, 12, 110, 760 - 24 * k, c), (0, 12, 126, 760 - 24 * k, 'b and more')]
mkpdf.build(sys.argv[1], [tx, ma], [page])
