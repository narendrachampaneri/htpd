# the pieces of large brackets in the font Symbol that every PDF program has (not embedded, own encoding), as Word and MathType use it
import sys
def pdf(path, content, fonts):
    objs = [b'<< /Type /Catalog /Pages 2 0 R >>', b'<< /Type /Pages /Kids [3 0 R] /Count 1 >>',
            b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Contents 4 0 R /Resources << /Font << ' + b' '.join(b'/F%d %s' % (i, f) for i, f in enumerate(fonts)) + b' >> >> >>',
            b'<< /Length %d >>\nstream\n' % len(content) + content + b'\nendstream']
    out = b'%PDF-1.7\n'; at = []
    for n, o in enumerate(objs, 1):
        at.append(len(out)); out += b'%d 0 obj\n' % n + o + b'\nendobj\n'
    x = len(out)
    out += b'xref\n0 %d\n0000000000 65535 f \n' % (len(objs) + 1) + b''.join(b'%010d 00000 n \n' % a for a in at)
    out += b'trailer << /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(objs) + 1, x)
    open(path, 'wb').write(out)
if __name__ == '__main__':
    T, S = b'<< /Type /Font /Subtype /Type1 /BaseFont /Times-Roman >>', b'<< /Type /Font /Subtype /Type1 /BaseFont /Symbol >>'
    def t(x, y, f, s, size=12): return b'BT /F%d %d Tf %d %d Td (%s) Tj ET\n' % (f, size, x, y, s)
    c = t(72, 760, 0, b'The matrix of the system is given by')
    # a 2 x 2 matrix in square brackets, one in round ones, a brace with two cases
    for k, (l, r) in enumerate(((b'\\351', b'\\371'), (b'\\352', b'\\372'), (b'\\353', b'\\373'))):
        c += t(100, 720 - 12 * k, 1, l) + t(160, 720 - 12 * k, 1, r)
    c += t(112, 717, 0, b'a') + t(140, 717, 0, b'b') + t(112, 699, 0, b'c') + t(140, 699, 0, b'd')
    for k, (l, r) in enumerate(((b'\\346', b'\\366'), (b'\\347', b'\\367'), (b'\\350', b'\\370'))):
        c += t(100, 640 - 12 * k, 1, l) + t(160, 640 - 12 * k, 1, r)
    c += t(112, 637, 0, b'a') + t(140, 637, 0, b'b') + t(112, 619, 0, b'c') + t(140, 619, 0, b'd')
    for k, l in enumerate((b'\\354', b'\\355', b'\\356')): c += t(100, 560 - 12 * k, 1, l)
    c += t(112, 557, 0, b'1 if x is even') + t(112, 539, 0, b'0 if x is odd')
    pdf(sys.argv[1], c, [T, S])
