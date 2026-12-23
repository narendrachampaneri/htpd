# hostile2.py N OUT : N text objects, each a long line of one character with a code and one character without a code
import sys, zlib
n, out = int(sys.argv[1]), sys.argv[2]
def stream(d, extra=b''):
    z = zlib.compress(d, 9)
    return b'<< /Length %d /Filter /FlateDecode %s >>\nstream\n' % (len(z), extra) + z + b'\nendstream'
S = b'<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /ToUnicode 5 0 R >>'
tu = b'/CIDInit /ProcSet findresource begin 12 dict begin begincmap /CMapType 2 def 1 begincodespacerange <00> <FF> endcodespacerange 2 beginbfchar <23> <0023> <24> <E100> endbfchar endcmap end end'
# small text: a line of 1000 characters is 390 points wide
c = b''.join(b'BT /F 0.7 Tf %d %d Td (%s) Tj ET\n' % (10 + k % 7, 10 + k % 800, b'#' * (1150 + k % 60) + b'$') for k in range(n))
objs = [b'<< /Type /Catalog /Pages 2 0 R >>', b'<< /Type /Pages /Kids [3 0 R] /Count 1 >>',
        b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Contents 4 0 R /Resources << /Font << /F %s >> >> >>' % S,
        stream(c), stream(tu)]
o = b'%PDF-1.7\n'; at = []
for k, ob in enumerate(objs, 1): at.append(len(o)); o += b'%d 0 obj\n' % k + ob + b'\nendobj\n'
x = len(o)
o += b'xref\n0 %d\n0000000000 65535 f \n' % (len(objs) + 1) + b''.join(b'%010d 00000 n \n' % a for a in at) + b'trailer << /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(objs) + 1, x)
open(out, 'wb').write(o)
print(n, len(o), 'bytes')
