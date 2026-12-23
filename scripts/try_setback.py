import sys; sys.path.insert(0,'/home/user/htpd/tests/data'); from make_test_pdfs import raw_pdf
def make(name,text):
    raw_pdf(f'/tmp/htpd-work/try/{name}.pdf',[b'<< /Type /Catalog /Pages 2 0 R >>',b'<< /Type /Pages /Kids [3 0 R] /Count 1 >>',
        b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >>',
        b'<< /Length %d >>\nstream\n'%len(text)+text+b'\nendstream', b'<< /Type /Font /Subtype /Type1 /BaseFont /Times-Italic /Encoding /WinAnsiEncoding >>'])
# "Gunes" with the two dots of the u stored behind the n
make('a',b'BT /F1 20 Tf 72 400 Td (Gun) Tj 15.5 0 Td (\\250) Tj 19 0 Td (es) Tj ET')
make('b',b'BT /F1 1 Tf 20 0 0 20 72 400 Tm (Gun) Tj 0.775 0 Td (\\250) Tj 0.95 0 Td (es) Tj ET')
# an index f above, an index z below, set back to the left
make('c',b'BT /F1 1 Tf 20 0 0 20 72 400 Tm (g) Tj 14 0 0 14 82 408 Tm (f) Tj -0.15 -0.9 Td (z) Tj ET')
make('d',b'BT /F1 1 Tf 20 0 0 20 72 400 Tm (g) Tj 14 0 0 14 82 403 Tm (f) Tj -0.55 -0.3 Td (z) Tj ET')
