#include <cstdio>
#include <cstdlib>
#include "fpdfview.h"
#include "fpdf_text.h"
int main(int argc, char** argv) {
    FPDF_InitLibrary();
    FPDF_DOCUMENT d = FPDF_LoadDocument(argv[1], nullptr);
    FPDF_PAGE p = FPDF_LoadPage(d, argc > 2 ? std::atoi(argv[2]) : 0);
    FPDF_TEXTPAGE t = FPDFText_LoadPage(p);
    const int n = FPDFText_CountChars(t);
    for (int i = 0; i < n && i < 60; ++i) {
        double l = 0, r = 0, b = 0, tp = 0, x = 0, y = 0;
        FPDFText_GetCharBox(t, i, &l, &r, &b, &tp); FPDFText_GetCharOrigin(t, i, &x, &y);
        std::printf("%3d U+%04X gen %d box %.2f..%.2f  %.2f..%.2f origin %.2f %.2f size %.2f\n", i, FPDFText_GetUnicode(t, i), FPDFText_IsGenerated(t, i), l, r, b, tp, x, y, FPDFText_GetFontSize(t, i));
    }
}
