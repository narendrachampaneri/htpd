# hostile.py KIND N OUT : PDFs made to cost much
import sys, zlib
kind, n, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
def stream(d, extra=b''): 
    z = zlib.compress(d, 9)
    return b'<< /Length %d /Filter /FlateDecode %s >>\nstream\n' % (len(z), extra) + z + b'\nendstream'
S = b'<< /Type /Font /Subtype /Type1 /BaseFont /Symbol /ToUnicode 5 0 R >>'
tu = b'/CIDInit /ProcSet findresource begin 12 dict begin begincmap /CMapType 2 def 1 begincodespacerange <00> <FF> endcodespacerange 1 beginbfrange <21> <FE> <E100> endbfrange endcmap end end'
if kind == 'wide':      # text objects of two characters far apart: each picture just below the limit of 4 million points
    c = b''.join(b'BT /F 12 Tf 10 %d Td [(\\%03o\\%03o) -900000 (\\%03o)] TJ ET\n' % (10 + k % 800, 0o101 + k % 50, 0o101 + k // 50 % 50, 0o261) for k in range(n))
elif kind == 'many':    # many characters without a code, in lines
    c = b''.join(b'BT /F 1 Tf %d %d Td (%s) Tj ET\n' % (10, 10 + k % 800, b'\\261' * 100) for k in range(n // 100))
elif kind == 'single':  # each in a text object of its own
    c = b''.join(b'BT /F 8 Tf %d %d Td (\\%03o) Tj ET\n' % (10 + k % 500, 10 + k % 800, 0o101 + k % 50) for k in range(n))
elif kind == 'long':    # all in one text object
    c = b'BT /F 1 Tf 10 10 Td (%s) Tj ET\n' % (b'\\261' * n)
objs = [b'<< /Type /Catalog /Pages 2 0 R >>', b'<< /Type /Pages /Kids [3 0 R] /Count 1 >>',
        b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Contents 4 0 R /Resources << /Font << /F %s >> >> >>' % S,
        stream(c), stream(tu)]
o = b'%PDF-1.7\n'; at = []
for k, ob in enumerate(objs, 1): at.append(len(o)); o += b'%d 0 obj\n' % k + ob + b'\nendobj\n'
x = len(o)
o += b'xref\n0 %d\n0000000000 65535 f \n' % (len(objs) + 1) + b''.join(b'%010d 00000 n \n' % a for a in at) + b'trailer << /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(objs) + 1, x)
open(out, 'wb').write(o)
print(kind, n, len(o), 'bytes')
