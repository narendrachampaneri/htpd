// why is the drawing of a text object empty?
#include <cstdio>
#include <cmath>
#include <map>
#include <string>
#include "fpdfview.h"
#include "fpdf_edit.h"
#include "fpdf_text.h"
int main(int, char** argv) {
    FPDF_InitLibrary(); FPDF_DOCUMENT d = FPDF_LoadDocument(argv[1], nullptr); int shown = 0, total = 0, empty = 0; std::map<std::string, int> why;
    for (int pg = 0; pg < FPDF_GetPageCount(d); ++pg) { FPDF_PAGE p = FPDF_LoadPage(d, pg); FPDF_TEXTPAGE t = FPDFText_LoadPage(p); FPDF_PAGEOBJECT last = nullptr;
        for (int i = 0; i < FPDFText_CountChars(t); ++i) { FPDF_PAGEOBJECT o = FPDFText_GetTextObject(t, i); if (!o || o == last || FPDFText_GetUnicode(t, i) == 32) continue; last = o; ++total;
            FS_MATRIX m{}; FPDFPageObj_GetMatrix(o, &m); float size = 0; FPDFTextObj_GetFontSize(o, &size); float l, b, r, tt; FPDFPageObj_GetBounds(o, &l, &b, &r, &tt);
            FPDF_BITMAP bm = FPDFTextObj_GetRenderedBitmap(d, p, o, 4.0f); long sum = 0; int w = 0, h = 0; if (bm) { w = FPDFBitmap_GetWidth(bm); h = FPDFBitmap_GetHeight(bm); const auto* q = static_cast<const unsigned char*>(FPDFBitmap_GetBuffer(bm)); const int st = FPDFBitmap_GetStride(bm); for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) sum += q[y * st + x * 4 + 3]; FPDFBitmap_Destroy(bm); }
            char key[90]; std::snprintf(key, sizeof key, "bitmap %d, mode %d, format alpha %s", bm != nullptr, FPDFTextObj_GetTextRenderMode(o), sum > 0 ? "yes" : "NO"); ++why[key];
            if (sum == 0) { ++empty; if (shown++ < 6) { unsigned short buf[60] = {}; FPDFTextObj_GetText(o, t, buf, sizeof buf); std::string s; for (int k = 0; k < 40 && buf[k]; ++k) s += buf[k] < 128 ? char(buf[k]) : '?'; std::printf("page %d object '%s' matrix %.3f %.3f %.3f %.3f %.1f %.1f size %.2f bounds %.1f %.1f %.1f %.1f picture %dx%d mode %d\n", pg + 1, s.c_str(), m.a, m.b, m.c, m.d, m.e, m.f, size, l, b, r, tt, w, h, FPDFTextObj_GetTextRenderMode(o)); } }
        } FPDFText_ClosePage(t); FPDF_ClosePage(p); }
    std::printf("%d objects, %d empty\n", total, empty); for (auto& [k, n] : why) std::printf("  %s: %d\n", k.c_str(), n);
}
