// probe2 FILE.pdf LOW HIGH : the characters whose code is in [LOW, HIGH] (hex): font, box and what the network says
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fpdfview.h>
#include <fpdf_text.h>
#include <fpdf_edit.h>
#include "htpd/pdf_reader.hpp"
int main(int argc, char** argv) {
    auto pdf = htpd::PdfDocument::open(argv[1]);
    const unsigned lo = std::strtoul(argv[2], nullptr, 16), hi = std::strtoul(argv[3], nullptr, 16);
    FPDF_DOCUMENT doc = FPDF_LoadDocument(argv[1], nullptr);
    for (int p = 0; p < pdf->page_count(); ++p) {
        auto cs = pdf->drawn_characters(p);
        FPDF_PAGE page = FPDF_LoadPage(doc, p); FPDF_TEXTPAGE tp = FPDFText_LoadPage(page);
        std::size_t k = 0;
        for (int i = 0; i < FPDFText_CountChars(tp); ++i) {
            const unsigned cp = FPDFText_GetUnicode(tp, i);
            if (FPDFText_GetTextObject(tp, i) == nullptr || cp == ' ' || cp == 0xA0 || FPDFText_IsGenerated(tp, i) == 1) continue;
            while (k < cs->size() && false) ++k;
            if (cp >= lo && cp <= hi) {
                char name[100] = {}; int fl = 0; FPDFText_GetFontInfo(tp, i, name, 100, &fl);
                double l, r, b, t; FPDFText_GetCharBox(tp, i, &l, &r, &b, &t);
                double x, y; FPDFText_GetCharOrigin(tp, i, &x, &y);
                const double s = FPDFText_GetFontSize(tp, i);
                FS_MATRIX m; FPDFText_GetMatrix(tp, i, &m);
                std::printf("p%d %s %04X size %.1f matrix %.2f %.2f box %.2f..%.2f %.2f..%.2f\n", p + 1, name, cp, s, m.a, m.d, (l - x) / s, (r - x) / s, (b - y) / s, (t - y) / s);
            }
        }
        FPDFText_ClosePage(tp); FPDF_ClosePage(page);
    }
}
