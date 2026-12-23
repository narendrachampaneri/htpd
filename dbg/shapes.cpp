// for every different (font object, character) of a PDF: is the outline PDFium gives for the character the one that stands on the page?
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include "fpdfview.h"
#include "fpdf_edit.h"
#include "fpdf_text.h"
struct B { double l = 1e9, b = 1e9, r = -1e9, t = -1e9; };
int main(int argc, char** argv) {
    FPDF_InitLibrary();
    FPDF_DOCUMENT d = FPDF_LoadDocument(argv[1], nullptr); if (!d) return 1;
    const bool all = argc > 2;
    std::map<std::pair<FPDF_FONT, unsigned>, int> seen; std::map<std::string, int> count;
    for (int pg = 0; pg < FPDF_GetPageCount(d); ++pg) {
        FPDF_PAGE p = FPDF_LoadPage(d, pg); FPDF_TEXTPAGE t = FPDFText_LoadPage(p); const int n = FPDFText_CountChars(t);
        for (int i = 0; i < n; ++i) {
            const unsigned u = FPDFText_GetUnicode(t, i);
            if (FPDFText_IsGenerated(t, i) == 1 || u == 32 || u == 160) continue;
            const FPDF_PAGEOBJECT o = FPDFText_GetTextObject(t, i); if (!o) continue;
            const FPDF_FONT f = FPDFTextObj_GetFont(o); if (!f) continue;
            if (seen[{f, u}]++) continue;
            FS_MATRIX m{}; FPDFText_GetMatrix(t, i, &m); float size = 0; FPDFTextObj_GetFontSize(o, &size);
            double l = 0, r = 0, b = 0, tp = 0, x = 0, y = 0; FPDFText_GetCharBox(t, i, &l, &r, &b, &tp); FPDFText_GetCharOrigin(t, i, &x, &y);
            B g; const FPDF_GLYPHPATH path = FPDFFont_GetGlyphPath(f, u, 1000.0f); const int k = path ? FPDFGlyphPath_CountGlyphSegments(path) : -1;
            for (int s = 0; s < k; ++s) { float px = 0, py = 0; FPDFPathSegment_GetPoint(FPDFGlyphPath_GetGlyphPathSegment(path, s), &px, &py); px *= 1000; py *= 1000; g.l = std::min<double>(g.l, px); g.r = std::max<double>(g.r, px); g.b = std::min<double>(g.b, py); g.t = std::max<double>(g.t, py); }
            const double sx = std::hypot(m.a, m.b) * size, sy = std::hypot(m.c, m.d) * size;   // size on the page
            char name[128] = {}; FPDFFont_GetBaseFontName(f, name, sizeof name);
            const bool upright = std::fabs(m.b) < 1e-3 && std::fabs(m.c) < 1e-3 && m.a > 0 && m.d > 0;
            const double cl = (l - x) / sx * 1000, cr = (r - x) / sx * 1000, cb = (b - y) / sy * 1000, ct = (tp - y) / sy * 1000;
            const char* verdict = k < 0 ? "no path" : k == 0 ? "empty path" : !upright ? "turned" : std::fabs(cl - g.l) < 25 && std::fabs(cr - g.r) < 25 && std::fabs(cb - g.b) < 25 && std::fabs(ct - g.t) < 25 ? "same box" : "OTHER box";
            const bool bad = u < 32 || (u >= 127 && u < 160) || (u >= 0xE000 && u <= 0xF8FF) || u >= 0xFFF0;
            ++count[std::string(bad ? "bad code: " : "good code: ") + verdict];
            if (all && (bad || std::string(verdict) == "OTHER box")) std::printf("p%d %-34s U+%04X err %d embedded %d segs %d %s  page %.0f %.0f %.0f %.0f path %.0f %.0f %.0f %.0f\n", pg + 1, name, u, FPDFText_HasUnicodeMapError(t, i), FPDFFont_GetIsEmbedded(f), k, verdict, cl, cb, cr, ct, g.l, g.b, g.r, g.t);
        }
        FPDFText_ClosePage(t); FPDF_ClosePage(p);
    }
    for (const auto& [a, c] : count) std::printf("COUNT\t%s\t%d\n", a.c_str(), c);
}
