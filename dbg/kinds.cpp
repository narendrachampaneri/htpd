// trial: hidden pieces of every page, by what hides them: a clip side inside the page, or only the edge of the page; inside a form or not
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include <fpdfview.h>
#include <fpdf_edit.h>
#include <fpdf_text.h>
#include <fpdf_transformpage.h>
struct A { float a, b, c, d, e, f; void apply(float x, float y, float& X, float& Y) const { X = a * x + c * y + e; Y = b * x + d * y + f; } };
A then(const A& p, const A& q) { return {q.a * p.a + q.c * p.b, q.b * p.a + q.d * p.b, q.a * p.c + q.c * p.d, q.b * p.c + q.d * p.d, q.a * p.e + q.c * p.f + q.e, q.b * p.e + q.d * p.f + q.f}; }
struct Box { float x0, y0, x1, y1; bool operator==(const Box&) const = default; };
struct Where { Box clip; bool form; bool operator==(const Where&) const = default; };
using Map = std::unordered_map<FPDF_PAGEOBJECT, Where>;
constexpr float M = 1e6f;
void walk(FPDF_PAGEOBJECT o, const A& t, Box area, bool form, Map& out) {
    const int type = FPDFPageObj_GetType(o); if (type != FPDF_PAGEOBJ_TEXT && type != FPDF_PAGEOBJ_FORM) return;
    const FPDF_CLIPPATH clip = FPDFPageObj_GetClipPath(o);
    for (int p = 0, n = FPDFClipPath_CountPaths(clip); p < n; ++p) {
        Box b{1e30f, 1e30f, -1e30f, -1e30f}; const int segs = FPDFClipPath_CountPathSegments(clip, p);
        for (int s = 0; s < segs; ++s) { float x, y, X, Y; if (!FPDFPathSegment_GetPoint(FPDFClipPath_GetPathSegment(clip, p, s), &x, &y)) continue; t.apply(x, y, X, Y); b.x0 = std::min(b.x0, X); b.x1 = std::max(b.x1, X); b.y0 = std::min(b.y0, Y); b.y1 = std::max(b.y1, Y); }
        if (b.x0 <= b.x1) area = {std::max(area.x0, b.x0), std::max(area.y0, b.y0), std::min(area.x1, b.x1), std::min(area.y1, b.y1)};
    }
    if (type == FPDF_PAGEOBJ_TEXT) { out[o] = {area, form}; return; }
    FS_MATRIX m{1, 0, 0, 1, 0, 0}; FPDFPageObj_GetMatrix(o, &m); const A inner = then({m.a, m.b, m.c, m.d, m.e, m.f}, t);
    for (int k = 0, n = FPDFFormObj_CountObjects(o); k < n; ++k) walk(FPDFFormObj_GetObject(o, k), inner, area, true, out);
}
int main(int argc, char** argv) {
    FPDF_InitLibrary();
    for (int a = 1; a < argc; ++a) {
        FPDF_DOCUMENT doc = FPDF_LoadDocument(argv[a], nullptr); if (!doc) continue;
        for (int p = 0; p < FPDF_GetPageCount(doc); ++p) {
            FPDF_PAGE page = FPDF_LoadPage(doc, p); if (!page) continue;
            const float w = FPDF_GetPageWidthF(page), h = FPDF_GetPageHeightF(page);
            int x0, y0, x1, y1, x2, y2; const int S = 100; FPDF_PageToDevice(page, 0, 0, w * S, h * S, 0, 0, 0, &x0, &y0); FPDF_PageToDevice(page, 0, 0, w * S, h * S, 0, 1000, 0, &x1, &y1); FPDF_PageToDevice(page, 0, 0, w * S, h * S, 0, 0, 1000, &x2, &y2);
            const A t{(x1 - x0) / 1000.f / S, (y1 - y0) / 1000.f / S, (x2 - x0) / 1000.f / S, (y2 - y0) / 1000.f / S, x0 / float(S), y0 / float(S)};
            Map areas; for (int k = 0, n = FPDFPage_CountObjects(page); k < n; ++k) walk(FPDFPage_GetObject(page, k), t, {-M, -M, M, M}, false, areas);
            FPDF_TEXTPAGE tp = FPDFText_LoadPage(page); const int n = FPDFText_CountChars(tp);
            struct Piece { long n = 0; bool seen = false, cut = true; std::string text; Where w{}; }; std::vector<Piece> pieces; Piece now;
            const auto end = [&] { if (now.n) pieces.push_back(now); now = {}; };
            Where current{};
            for (int i = 0; i < n; ++i) {
                const unsigned cp = FPDFText_GetUnicode(tp, i); if (cp == '\r' || cp == '\n') { end(); continue; }
                const bool ink = cp > 0x20 && cp != 0xA0 && FPDFText_IsGenerated(tp, i) != 1;
                if (ink) { const auto at = areas.find(FPDFText_GetTextObject(tp, i)); const Where v = at == areas.end() ? Where{{-M, -M, M, M}, false} : at->second; if (!(v == current)) { end(); current = v; } }
                if (cp >= 0x20) now.text += cp < 0x80 ? char(cp) : '?';
                if (!ink) continue;
                now.w = current; ++now.n;
                double l, r, b, tt, ox, oy; if (!FPDFText_GetCharBox(tp, i, &l, &r, &b, &tt) || !FPDFText_GetCharOrigin(tp, i, &ox, &oy)) { now.seen = true; continue; }
                float X[2], Y[2], OX, OY; t.apply(l, b, X[0], Y[0]); t.apply(r, tt, X[1], Y[1]); t.apply(ox, oy, OX, OY); const Box g{std::min(X[0], X[1]), std::min(Y[0], Y[1]), std::max(X[0], X[1]), std::max(Y[0], Y[1])};
                const auto out = [&](const Box& c) { return (g.x1 <= c.x0 || g.x0 >= c.x1 || g.y1 <= c.y0 || g.y0 >= c.y1) && (OX <= c.x0 || OX >= c.x1 || OY <= c.y0 || OY >= c.y1); };
                const Box& c = current.clip; const Box area{std::max(c.x0, 0.f), std::max(c.y0, 0.f), std::min(c.x1, w), std::min(c.y1, h)};
                if (!out(area)) now.seen = true;
                // the sides of the clip that lie inside the page (more than 2 points from its edge)
                const Box in{c.x0 > 2 ? c.x0 : -M, c.y0 > 2 ? c.y0 : -M, c.x1 < w - 2 ? c.x1 : M, c.y1 < h - 2 ? c.y1 : M};
                if (!out(in)) now.cut = false;
            }
            end(); bool any = false; for (const auto& q : pieces) any |= q.seen;
            if (any) for (const auto& q : pieces) if (!q.seen) std::printf("%s\t%s\t%ld\t%s p%d\t%.0f %.0f %.0f %.0f of %.0f %.0f\t%s\n", q.cut ? "CROP" : "EDGE", q.w.form ? "form" : "page", q.n, argv[a], p + 1, q.w.clip.x0, q.w.clip.y0, q.w.clip.x1, q.w.clip.y1, w, h, q.text.substr(0, 100).c_str());
            FPDFText_ClosePage(tp); FPDF_ClosePage(page);
        }
        FPDF_CloseDocument(doc);
    }
}
