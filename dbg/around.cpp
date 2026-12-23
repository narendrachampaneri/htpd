#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include "fpdfview.h"
#include "fpdf_text.h"
int main(int argc, char** argv) {
    FPDF_InitLibrary();
    FPDF_DOCUMENT d = FPDF_LoadDocument(argv[1], nullptr);
    FPDF_PAGE p = FPDF_LoadPage(d, argc > 2 ? std::atoi(argv[2]) : 0);
    FPDF_TEXTPAGE t = FPDFText_LoadPage(p);
    const int n = FPDFText_CountChars(t);
    const unsigned want = std::strtoul(argv[3], nullptr, 16); int shown = 0; for (int j = 0; j < n && shown < 4; ++j) if (FPDFText_GetUnicode(t, j) == want && ++shown) for (int i = std::max(0, j - 2); i < std::min(n, j + 5); ++i) {
        double l = 0, r = 0, b = 0, tp = 0, x = 0, y = 0;
        FPDFText_GetCharBox(t, i, &l, &r, &b, &tp); FPDFText_GetCharOrigin(t, i, &x, &y);
        std::printf("%3d U+%04X gen %d box %.2f..%.2f  %.2f..%.2f origin %.2f %.2f size %.2f\n", i, FPDFText_GetUnicode(t, i), FPDFText_IsGenerated(t, i), l, r, b, tp, x, y, FPDFText_GetFontSize(t, i));
    }
}
