// trial: which lines of a page can nobody see? prints per file: characters, hidden (whole lines), hidden in lines that are partly visible, and samples
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>
#include <set>
#include <fpdfview.h>
#include <fpdf_edit.h>
#include <fpdf_text.h>
#include <fpdf_transformpage.h>
struct A { float a, b, c, d, e, f; void apply(float x, float y, float& X, float& Y) const { X = a * x + c * y + e; Y = b * x + d * y + f; } };
A then(const A& p, const A& q) { return {q.a * p.a + q.c * p.b, q.b * p.a + q.d * p.b, q.a * p.c + q.c * p.d, q.b * p.c + q.d * p.d, q.a * p.e + q.c * p.f + q.e, q.b * p.e + q.d * p.f + q.f}; }
struct Box { float x0, y0, x1, y1; };
using Map = std::unordered_map<FPDF_PAGEOBJECT, Box>;
void walk(FPDF_PAGEOBJECT o, const A& t, Box area, Map& out) {
    const int type = FPDFPageObj_GetType(o);
    if (type != FPDF_PAGEOBJ_TEXT && type != FPDF_PAGEOBJ_FORM) return;
    const FPDF_CLIPPATH clip = FPDFPageObj_GetClipPath(o);
    for (int p = 0, n = FPDFClipPath_CountPaths(clip); p < n; ++p) {
        Box b{1e30f, 1e30f, -1e30f, -1e30f}; const int segs = FPDFClipPath_CountPathSegments(clip, p);
        for (int s = 0; s < segs; ++s) { float x, y, X, Y; if (!FPDFPathSegment_GetPoint(FPDFClipPath_GetPathSegment(clip, p, s), &x, &y)) continue; t.apply(x, y, X, Y); b.x0 = std::min(b.x0, X); b.x1 = std::max(b.x1, X); b.y0 = std::min(b.y0, Y); b.y1 = std::max(b.y1, Y); }
        if (segs > 0) { area.x0 = std::max(area.x0, b.x0); area.y0 = std::max(area.y0, b.y0); area.x1 = std::min(area.x1, b.x1); area.y1 = std::min(area.y1, b.y1); }
    }
    if (type == FPDF_PAGEOBJ_TEXT) { out[o] = area; return; }
    FS_MATRIX m{1, 0, 0, 1, 0, 0}; FPDFPageObj_GetMatrix(o, &m); const A inner = then({m.a, m.b, m.c, m.d, m.e, m.f}, t);
    for (int k = 0, n = FPDFFormObj_CountObjects(o); k < n; ++k) walk(FPDFFormObj_GetObject(o, k), inner, area, out);
}
std::vector<unsigned char> draw(FPDF_PAGE page, float scale) {
    const int w = int(FPDF_GetPageWidthF(page) * scale) + 1, h = int(FPDF_GetPageHeightF(page) * scale) + 1;
    FPDF_BITMAP b = FPDFBitmap_Create(w, h, 0); FPDFBitmap_FillRect(b, 0, 0, w, h, 0xFFFFFFFF); FPDF_RenderPageBitmap(b, page, 0, 0, w, h, 0, 0);
    const unsigned char* d = static_cast<const unsigned char*>(FPDFBitmap_GetBuffer(b)); std::vector<unsigned char> v(d, d + std::size_t(FPDFBitmap_GetStride(b)) * h); FPDFBitmap_Destroy(b); return v;
}
int main(int argc, char** argv) {
    FPDF_InitLibrary(); const bool show = argc > 2 && !std::strcmp(argv[1], "-v"); const bool proof = argc > 2 && !std::strcmp(argv[1], "-p"); long proved = 0, wrong = 0, control = 0;
    for (int a = show || proof ? 2 : 1; a < argc; ++a) {
        FPDF_DOCUMENT doc = FPDF_LoadDocument(argv[a], nullptr); if (!doc) continue;
        long all = 0, hid = 0, part = 0, outside_page = 0, partlines = 0; int pages = FPDF_GetPageCount(doc), only_hidden = 0; std::string pagelist;
        for (int p = 0; p < pages; ++p) {
            FPDF_PAGE page = FPDF_LoadPage(doc, p); if (!page) continue;
            const float w = FPDF_GetPageWidthF(page), h = FPDF_GetPageHeightF(page);
            int x0, y0, x1, y1, x2, y2; const int S = 100; FPDF_PageToDevice(page, 0, 0, w * S, h * S, 0, 0, 0, &x0, &y0); FPDF_PageToDevice(page, 0, 0, w * S, h * S, 0, 1000, 0, &x1, &y1); FPDF_PageToDevice(page, 0, 0, w * S, h * S, 0, 0, 1000, &x2, &y2);
            const A t{(x1 - x0) / 1000.f / S, (y1 - y0) / 1000.f / S, (x2 - x0) / 1000.f / S, (y2 - y0) / 1000.f / S, x0 / float(S), y0 / float(S)};
            Map areas; for (int k = 0, n = FPDFPage_CountObjects(page); k < n; ++k) walk(FPDFPage_GetObject(page, k), t, {0, 0, w, h}, areas);
            FPDF_TEXTPAGE tp = FPDFText_LoadPage(page); const int n = FPDFText_CountChars(tp);
            long line_all = 0, line_hidden = 0, line_out = 0, page_all = 0, page_hidden = 0; std::string text; std::set<FPDF_PAGEOBJECT> line_objects, hidden_objects, seen_objects;
            Box current{0, 0, 0, 0};
            const auto end = [&] {
                if (line_all > 0) { page_all += line_all; if (line_hidden == line_all) { hidden_objects.insert(line_objects.begin(), line_objects.end()); page_hidden += line_all; outside_page += line_out; if (show) std::printf("  HIDDEN p%d [%s]\n", p + 1, text.substr(0, 110).c_str()); }
                    else { seen_objects.insert(line_objects.begin(), line_objects.end()); } if (line_hidden && line_hidden != line_all) { part += line_hidden; ++partlines; if (show) std::printf("  PARTLY p%d %ld of %ld [%s]\n", p + 1, line_hidden, line_all, text.substr(0, 160).c_str()); } }
                line_all = line_hidden = line_out = 0; text.clear(); line_objects.clear(); };
            for (int i = 0; i < n; ++i) {
                const unsigned cp = FPDFText_GetUnicode(tp, i);
                if (cp == '\r' || cp == '\n') { end(); continue; }
                if (cp < 0x80 && cp >= 0x20) text += char(cp); else if (cp >= 0x80) text += '?';
                if (cp <= 0x20 || cp == 0xA0 || FPDFText_IsGenerated(tp, i) == 1) continue;
                { const auto at = areas.find(FPDFText_GetTextObject(tp, i)); const Box now = at == areas.end() ? Box{0, 0, w, h} : at->second; if (std::memcmp(&now, &current, sizeof now) != 0) { const std::string keep = text.empty() ? text : text.substr(text.size() - 1); if (!text.empty()) text.pop_back(); end(); text = keep; current = now; } }
                double l, r, b, tt; if (!FPDFText_GetCharBox(tp, i, &l, &r, &b, &tt)) continue;
                float X[2], Y[2]; t.apply(l, b, X[0], Y[0]); t.apply(r, tt, X[1], Y[1]); const Box g{std::min(X[0], X[1]), std::min(Y[0], Y[1]), std::max(X[0], X[1]), std::max(Y[0], Y[1])};
                const auto it = areas.find(FPDFText_GetTextObject(tp, i)); const Box area = it == areas.end() ? Box{0, 0, w, h} : it->second;
                const auto out = [&](const Box& c) { return g.x1 <= c.x0 || g.x0 >= c.x1 || g.y1 <= c.y0 || g.y0 >= c.y1; };
                line_objects.insert(FPDFText_GetTextObject(tp, i)); ++line_all; line_hidden += out(area); line_out += out({0, 0, w, h});
            }
            end(); all += page_all;
            if (page_hidden && page_hidden == page_all) { ++only_hidden; if (show) std::printf("  PAGE %d HAS ONLY HIDDEN TEXT (%ld)\n", p + 1, page_all); } else hid += page_hidden;
            if (proof && page_hidden && page_hidden != page_all) {
                const auto before = draw(page, 1.5f);
                for (FPDF_PAGEOBJECT o : hidden_objects) if (!seen_objects.count(o)) FPDFPageObj_SetIsActive(o, false);
                const auto after = draw(page, 1.5f); ++proved;
                if (before != after) { long d = 0; for (std::size_t q = 0; q < before.size(); ++q) d += before[q] != after[q]; ++wrong; std::printf("  DIFFERENT %s page %d: %ld bytes, %zu objects\n", argv[a], p + 1, d, hidden_objects.size()); }
                // control: without one visible text object the picture must change, or this test proves nothing
                int tried = 0; for (FPDF_PAGEOBJECT o : seen_objects) { if (++tried > 40) break; FPDFPageObj_SetIsActive(o, false); } control += draw(page, 1.5f) != after;
            }
            if (page_hidden) pagelist += std::to_string(p + 1) + " ";
            FPDFText_ClosePage(tp); FPDF_ClosePage(page);
        }
        if (!proof) std::printf("%s\tpages %d\tall %ld\thidden %ld\toutside page %ld\tcut away %ld\tin partly visible lines %ld (%ld lines)\tpages with only hidden text %d\n", argv[a], pages, all, hid, outside_page, hid - outside_page, part, partlines, only_hidden);
        FPDF_CloseDocument(doc);
    }
    if (proof) std::printf("PROOF pages %ld different %ld control %ld\n", proved, wrong, control);
}
