// print the places where a space made by PDFium is followed by a glyph left of the pen, by less than 2 font sizes
#include <cstdio>
#include <algorithm>
#include "fpdfview.h"
#include "fpdf_text.h"
int main(int argc, char** argv) {
    FPDF_InitLibrary();
    FPDF_DOCUMENT d = FPDF_LoadDocument(argv[1], nullptr); int shown = 0;
    for (int pg = 0; pg < FPDF_GetPageCount(d) && shown < 5; ++pg) {
        FPDF_PAGE p = FPDF_LoadPage(d, pg); FPDF_TEXTPAGE t = FPDFText_LoadPage(p); const int n = FPDFText_CountChars(t);
        for (int j = 1; j + 1 < n && shown < 5; ++j) {
            if (FPDFText_GetUnicode(t, j) != 32 || FPDFText_IsGenerated(t, j) != 1) continue;
            double x = 0, y = 0, nx = 0, ny = 0, l, r, b, tp; FPDFText_GetCharOrigin(t, j, &x, &y); FPDFText_GetCharOrigin(t, j + 1, &nx, &ny); FPDFText_GetCharBox(t, j - 1, &l, &r, &b, &tp);
            if (nx > x - 1 || nx < x - 15 || r < x + 0.5) continue;
            ++shown; std::printf("page %d\n", pg + 1);
            for (int i = std::max(0, j - 4); i < std::min(n, j + 4); ++i) {
                FPDFText_GetCharBox(t, i, &l, &r, &b, &tp); FPDFText_GetCharOrigin(t, i, &x, &y);
                std::printf("  U+%04X gen %d box %.2f..%.2f  %.2f..%.2f origin %.2f %.2f\n", FPDFText_GetUnicode(t, i), FPDFText_IsGenerated(t, i), l, r, b, tp, x, y);
            }
        }
    }
}
