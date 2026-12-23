// cut every different glyph of a PDF out of the drawing of its text object.  cut PDF [limit]  -> lines: font, code, codes of that font in the document, times, picture (24x24, hex)
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>
#include "fpdfview.h"
#include "fpdf_edit.h"
#include "fpdf_text.h"
constexpr int N = 24; constexpr double kLeft = -0.12, kTop = 0.92, kSpan = 1.24;   // the window in em: from the left of the origin, from above the baseline
using Picture = std::array<std::uint8_t, N * N>;
struct M { double a, b, c, d, e, f; };
static M inverse(const M& m) { const double k = m.a * m.d - m.b * m.c; return {m.d / k, -m.b / k, -m.c / k, m.a / k, (m.c * m.f - m.d * m.e) / k, (m.b * m.e - m.a * m.f) / k}; }
static void apply(const M& m, double x, double y, double& X, double& Y) { X = m.a * x + m.c * y + m.e; Y = m.b * x + m.d * y + m.f; }
struct Drawing { FPDF_BITMAP bitmap = nullptr; double left = 0, top = 0, scale = 1; };
static double seconds = 0; static int drawn = 0;
static std::optional<Picture> cut(FPDF_DOCUMENT doc, FPDF_PAGE page, FPDF_TEXTPAGE tp, int i, std::unordered_map<FPDF_PAGEOBJECT, Drawing>& drawings) {
    const FPDF_PAGEOBJECT o = FPDFText_GetTextObject(tp, i); FS_MATRIX pm{}, om{}; float size = 0;
    if (!o || !FPDFText_GetMatrix(tp, i, &pm) || !FPDFPageObj_GetMatrix(o, &om) || !FPDFTextObj_GetFontSize(o, &size) || size == 0) return {};
    const M m{pm.a, pm.b, pm.c, pm.d, pm.e, pm.f}, t{om.a, om.b, om.c, om.d, om.e, om.f};
    if (std::fabs(m.a * m.d - m.b * m.c) < 1e-9 || std::fabs(t.a * t.d - t.b * t.c) < 1e-9) return {};
    auto [it, fresh] = drawings.try_emplace(o); Drawing& d = it->second;
    if (fresh) {
        float l = 0, b = 0, r = 0, tt = 0; if (!FPDFPageObj_GetBounds(o, &l, &b, &r, &tt)) return {};
        d.left = l; d.top = tt; d.scale = N * 3 / kSpan / (std::fabs(size) * std::hypot(t.c, t.d));
        if ((r - l) * d.scale * (tt - b) * d.scale > 4e6) return {};
        const auto t0 = std::chrono::steady_clock::now();
        d.bitmap = FPDFTextObj_GetRenderedBitmap(doc, page, o, static_cast<float>(d.scale)); ++drawn;
        seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    }
    if (!d.bitmap) return {};
    double x = 0, y = 0, l = 0, r = 0, b = 0, tt = 0; FPDFText_GetCharOrigin(tp, i, &x, &y); FPDFText_GetCharBox(tp, i, &l, &r, &b, &tt);
    const M back = inverse(m); double ox = 0, oy = 0; apply(back, x, y, ox, oy);
    double bl = 1e9, br = -1e9; for (const auto& [cx, cy] : {std::pair{l, b}, {l, tt}, {r, b}, {r, tt}}) { double u = 0, v = 0; apply(back, cx, cy, u, v); bl = std::min(bl, (u - ox) / size); br = std::max(br, (u - ox) / size); }
    const auto* px = static_cast<const std::uint8_t*>(FPDFBitmap_GetBuffer(d.bitmap)); const int w = FPDFBitmap_GetWidth(d.bitmap), h = FPDFBitmap_GetHeight(d.bitmap), stride = FPDFBitmap_GetStride(d.bitmap);
    std::array<int, N * N> sum{}; int most = 0;
    for (int row = 0; row < N * 3; ++row) for (int col = 0; col < N * 3; ++col) {
        const double u = kLeft + (col + 0.5) * kSpan / (N * 3), v = kTop - (row + 0.5) * kSpan / (N * 3); if (u < bl - 0.03 || u > br + 0.03) continue;
        double X = 0, Y = 0; apply(t, ox + u * size, oy + v * size, X, Y);
        const int ix = static_cast<int>(std::floor((X - d.left) * d.scale)), iy = static_cast<int>(std::floor((d.top - Y) * d.scale));
        if (ix >= 0 && iy >= 0 && ix < w && iy < h) sum[static_cast<std::size_t>(row / 3 * N + col / 3)] += px[iy * stride + ix * 4 + 3];
    }
    for (const int s : sum) most = std::max(most, s);
    if (most < 9 * 40) return Picture{};   // nothing to see
    Picture p{}; for (std::size_t k = 0; k < p.size(); ++k) p[k] = static_cast<std::uint8_t>(sum[k] * 255 / most);
    return p;
}
int main(int argc, char** argv) {
    FPDF_InitLibrary(); FPDF_DOCUMENT d = FPDF_LoadDocument(argv[1], nullptr); if (!d) return 1;
    const std::size_t limit = argc > 2 ? std::strtoul(argv[2], nullptr, 10) : 20;
    struct Entry { int times = 0; Picture p{}; int state = 0; };
    std::map<std::tuple<std::string, unsigned, int, int, int, int>, Entry> all; std::map<std::string, std::set<unsigned>> codes;
    const auto t0 = std::chrono::steady_clock::now(); int small = 0;
    for (int pg = 0; pg < FPDF_GetPageCount(d); ++pg) {
        FPDF_PAGE p = FPDF_LoadPage(d, pg); FPDF_TEXTPAGE t = FPDFText_LoadPage(p); const int n = FPDFText_CountChars(t);
        std::unordered_map<FPDF_FONT, std::set<unsigned>> used; std::vector<FPDF_FONT> font(static_cast<std::size_t>(n > 0 ? n : 0), nullptr); FPDF_PAGEOBJECT last = nullptr; FPDF_FONT lf = nullptr;
        for (int i = 0; i < n; ++i) { const FPDF_PAGEOBJECT o = FPDFText_GetTextObject(t, i); if (!o || FPDFText_IsGenerated(t, i) == 1) continue; if (o != last) { last = o; lf = FPDFTextObj_GetFont(o); } font[static_cast<std::size_t>(i)] = lf; const unsigned u = FPDFText_GetUnicode(t, i); if (u != 32 && u != 160) used[lf].insert(u); }
        std::unordered_map<FPDF_FONT, std::string> names; std::unordered_map<FPDF_PAGEOBJECT, Drawing> drawings;
        for (int i = 0; i < n; ++i) {
            const FPDF_FONT f = font[static_cast<std::size_t>(i)]; const unsigned u = FPDFText_GetUnicode(t, i); if (!f || u == 32 || u == 160 || used[f].size() >= limit) continue;
            ++small; auto [ni, fresh] = names.try_emplace(f); if (fresh) { char name[200] = {}; FPDFFont_GetBaseFontName(f, name, sizeof name); ni->second = name; }
            double x = 0, y = 0, l = 0, r = 0, b = 0, tt = 0; FPDFText_GetCharOrigin(t, i, &x, &y); FPDFText_GetCharBox(t, i, &l, &r, &b, &tt); FS_MATRIX m{}; FPDFText_GetMatrix(t, i, &m); const double em = FPDFText_GetFontSize(t, i) * std::hypot(m.c, m.d) / 50;
            const auto q = [&](double v) { return static_cast<int>(std::lround(v / em)); };
            Entry& e = all[{ni->second, u, q(l - x), q(r - x), q(b - y), q(tt - y)}]; codes[ni->second].insert(u);
            if (e.times++ == 0) { if (const auto c = cut(d, p, t, i, drawings)) { e.p = *c; e.state = std::ranges::any_of(*c, [](auto v) { return v > 0; }) ? 1 : 2; } }
        }
        for (auto& [o, dr] : drawings) if (dr.bitmap) FPDFBitmap_Destroy(dr.bitmap);
        FPDFText_ClosePage(t); FPDF_ClosePage(p);
    }
    const double total = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); int bad = 0;
    for (const auto& [k, e] : all) { bad += e.state != 1; std::printf("GLYPH\t%s\t%X\t%zu\t%d\t%d\t", std::get<0>(k).c_str(), std::get<1>(k), codes[std::get<0>(k)].size(), e.times, e.state); for (const auto v : e.p) std::printf("%X", v >> 4); std::printf("\n"); }
    std::fprintf(stderr, "%s: %d characters in small fonts, %zu different glyphs, %d without a picture, %d drawings in %.1f ms, all %.1f ms\n", argv[1], small, all.size(), bad, drawn, seconds * 1000, total * 1000);
}
