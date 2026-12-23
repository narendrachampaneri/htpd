import sys, mkpdf
out, font, chars = sys.argv[1], sys.argv[2], sys.argv[3]
f = mkpdf.Font(font, 'ICONSX+Wingdings-Regular', lambda g, u: '\uf0fc')   # a code of the private use area, as Word writes for Wingdings
page = [(0, 20, 30 + i % 20 * 42, 40 + i // 20 * 40, c) for i, c in enumerate(chars)]
mkpdf.build(out, [f], [page], (900, 300))
