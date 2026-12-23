# A PDF with TrueType fonts as CID fonts (Identity-H). codes: 'right' ToUnicode, 'none', or a dict gid -> unicode string
import struct, zlib
from fontTools.ttLib import TTFont

class Font:
    def __init__(self, path, name, codes='right', index=0):
        self.tt = TTFont(path, fontNumber=index) if str(path).endswith('.ttc') else TTFont(path)
        self.data = open(path, 'rb').read()
        self.name, self.codes = name, codes
        self.cmap, self.order = self.tt.getBestCmap(), self.tt.getGlyphOrder()
        self.em = self.tt['head'].unitsPerEm
        self.used = {}
    def gids(self, text):
        out = []
        for c in text:
            if isinstance(c, int): out.append(c); continue
            g = self.cmap.get(ord(c))
            if g is None: continue
            gid = self.tt.getGlyphID(g); self.used.setdefault(gid, c); out.append(gid)
        return out
    def width(self, gid): return self.tt['hmtx'][self.order[gid]][0] * 1000 // self.em

def stream(data, extra=b''):
    z = zlib.compress(data, 1)
    return b'<< /Length %d /Filter /FlateDecode %s >>\nstream\n' % (len(z), extra) + z + b'\nendstream'

def tounicode(pairs):
    out = b'/CIDInit /ProcSet findresource begin 12 dict begin begincmap /CMapType 2 def 1 begincodespacerange <0000> <FFFF> endcodespacerange\n'
    pairs = list(pairs)
    for i in range(0, len(pairs), 100):
        part = pairs[i:i + 100]
        out += b'%d beginbfchar\n' % len(part) + b''.join(b'<%04X> <%s>\n' % (g, u.encode('utf-16-be').hex().encode()) for g, u in part) + b'endbfchar\n'
    return out + b'endcmap end end'

def build(path, fonts, pages, mediabox=(595, 842), raw=None):
    """pages: list of lists of (font index, size, x, y, text); text: string or gids. raw: bytes added to each content"""
    objs = [b'<< /Type /Catalog /Pages 2 0 R >>', None]
    contents = []
    for page in pages:
        c = b''
        for item in page:
            if isinstance(item, bytes): c += item + b'\n'; continue
            f, size, x, y, text = item
            c += b'BT /F%d %g Tf %g %g Td <%s> Tj ET\n' % (f, size, x, y, b''.join(b'%04X' % g for g in fonts[f].gids(text)))
        contents.append(c)
    fontrefs = []
    for f in fonts:
        gids = sorted(f.used)
        base = len(objs) + 1
        if len(f.data) and base:
            pass
        objs.append(stream(f.data, b'/Length1 %d' % len(f.data)))
        ff = len(objs)
        tu = None
        if f.codes != 'none':
            pairs = [(g, f.used[g]) for g in gids] if f.codes == 'right' else [(g, f.codes(g, f.used[g])) for g in gids]
            pairs = [(g, u) for g, u in pairs if u is not None]
            objs.append(stream(tounicode(pairs))); tu = len(objs)
        w = b' '.join(b'%d [%d]' % (g, f.width(g)) for g in gids)
        name = f.name.encode()
        objs.append(b'<< /Type /FontDescriptor /FontName /%s /Flags 4 /FontBBox [-500 -500 1500 1200] /Ascent 900 /Descent -200 /ItalicAngle 0 /CapHeight 700 /StemV 80 /FontFile2 %d 0 R >>' % (name, ff))
        fd = len(objs)
        objs.append(b'<< /Type /Font /Subtype /Type0 /BaseFont /%s /Encoding /Identity-H %s /DescendantFonts [<< /Type /Font /Subtype /CIDFontType2 /BaseFont /%s /CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) /Supplement 0 >> /CIDToGIDMap /Identity /DW 1000 /W [%s] /FontDescriptor %d 0 R >>] >>'
                    % (name, b'/ToUnicode %d 0 R' % tu if tu else b'', name, w, fd))
        fontrefs.append(len(objs))
    res = b'<< /Font << ' + b' '.join(b'/F%d %d 0 R' % (i, r) for i, r in enumerate(fontrefs)) + b' >> >>'
    kids = []
    for c in contents:
        objs.append(stream(c)); cr = len(objs)
        objs.append(b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %g %g] /Resources %s /Contents %d 0 R >>' % (*mediabox, res, cr))
        kids.append(len(objs))
    objs[1] = b'<< /Type /Pages /Kids [%s] /Count %d >>' % (b' '.join(b'%d 0 R' % k for k in kids), len(kids))
    out = b'%PDF-1.7\n'; at = []
    for n, o in enumerate(objs, 1):
        at.append(len(out)); out += b'%d 0 obj\n' % n + o + b'\nendobj\n'
    x = len(out)
    out += b'xref\n0 %d\n0000000000 65535 f \n' % (len(objs) + 1) + b''.join(b'%010d 00000 n \n' % a for a in at)
    out += b'trailer << /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(objs) + 1, x)
    open(path, 'wb').write(out)
