#include <cstdio>
#include <cstdlib>
#include <fpdfview.h>
#include <fpdf_edit.h>
#include <fpdf_transformpage.h>
int main(int argc, char** argv) {
    FPDF_InitLibrary();
    for (int a = 1; a + 1 < argc; a += 2) {
        FPDF_DOCUMENT d = FPDF_LoadDocument(argv[a], nullptr); FPDF_PAGE p = FPDF_LoadPage(d, std::atoi(argv[a + 1]) - 1);
        float m[4] = {}, c[4] = {}; const bool hm = FPDFPage_GetMediaBox(p, m, m + 1, m + 2, m + 3), hc = FPDFPage_GetCropBox(p, c, c + 1, c + 2, c + 3);
        FS_SIZEF by; FPDF_GetPageSizeByIndexF(d, std::atoi(argv[a + 1]) - 1, &by);
        std::printf("%s p%s rotation %d width %.1f height %.1f by index %.1f x %.1f media(%d) %.0f %.0f %.0f %.0f crop(%d) %.0f %.0f %.0f %.0f\n", argv[a], argv[a + 1], FPDFPage_GetRotation(p), FPDF_GetPageWidthF(p), FPDF_GetPageHeightF(p), by.width, by.height, hm, m[0], m[1], m[2], m[3], hc, c[0], c[1], c[2], c[3]);
    }
}
