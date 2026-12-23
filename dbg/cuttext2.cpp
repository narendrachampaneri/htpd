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
    // cuttext PDF OUT : every different glyph with its picture, and the text of every page as pairs (code, glyph)
    FPDF_InitLibrary(); FPDF_DOCUMENT d = FPDF_LoadDocument(argv[1], nullptr); if (!d || argc < 3) return 1;
    std::FILE* out = std::fopen(argv[2], "wb"); if (!out) return 1;
    std::map<std::tuple<std::string, unsigned, int, int, int, int>, int> all; std::map<std::string, int> fonts; int next = 0;
    for (int pg = 0; pg < FPDF_GetPageCount(d) && pg < 40; ++pg) {
        FPDF_PAGE p = FPDF_LoadPage(d, pg); FPDF_TEXTPAGE t = FPDFText_LoadPage(p); const int n = FPDFText_CountChars(t);
        std::unordered_map<FPDF_PAGEOBJECT, Drawing> drawings; std::unordered_map<FPDF_FONT, std::set<unsigned>> used; std::unordered_map<FPDF_FONT, std::string> names; std::string line = "PAGE";
        for (int i = 0; i < n; ++i) { const FPDF_PAGEOBJECT o = FPDFText_GetTextObject(t, i); if (o && FPDFText_IsGenerated(t, i) != 1) { const unsigned u = FPDFText_GetUnicode(t, i); if (u != 32 && u != 160) used[FPDFTextObj_GetFont(o)].insert(u); } }
        for (int i = 0; i < n; ++i) {
            const unsigned u = FPDFText_GetUnicode(t, i); const FPDF_PAGEOBJECT o = FPDFText_GetTextObject(t, i);
            if (!o || FPDFText_IsGenerated(t, i) == 1 || u == 32 || u == 160 || u == 10 || u == 13) { line += " 20:-1"; continue; }
            const FPDF_FONT f = FPDFTextObj_GetFont(o); auto [ni, fresh] = names.try_emplace(f); if (fresh) { char name[200] = {}; FPDFFont_GetBaseFontName(f, name, sizeof name); ni->second = name; for (char& c : ni->second) if (static_cast<unsigned char>(c) < 33) c = '_'; }
            double x = 0, y = 0, l = 0, r = 0, b = 0, tt = 0; FPDFText_GetCharOrigin(t, i, &x, &y); FPDFText_GetCharBox(t, i, &l, &r, &b, &tt); FS_MATRIX m{}; FPDFText_GetMatrix(t, i, &m); const double em = FPDFText_GetFontSize(t, i) * std::hypot(m.c, m.d) / 50;
            const auto q = [&](double v) { return em > 0 ? static_cast<int>(std::lround(v / em)) : 0; };
            int extra = 0; if (u == 0xFFFD) { const auto c = cut(d, p, t, i, drawings); if (c) { unsigned h = 0; for (const auto v : *c) h = h * 31 + (v >> 6); extra = static_cast<int>(h % 1000003); } }
            auto [e, first] = all.try_emplace({ni->second + (extra ? "#" + std::to_string(extra) : ""), u, q(l - x), q(r - x), q(b - y), q(tt - y)}, next);
            if (first) {
                ++next; const auto c = cut(d, p, t, i, drawings); const bool seen = c && std::ranges::any_of(*c, [](auto v) { return v > 0; });
                std::fprintf(out, "SHAPE %d %s %X %zu ", e->second, ni->second.empty() ? "?" : ni->second.c_str(), u, used[f].size());
                if (!seen) std::fputs(c ? "empty" : "none", out); else for (const auto v : *c) std::fprintf(out, "%02X", v);
                std::fputc('\n', out);
            }
            char part[40]; std::snprintf(part, sizeof part, " %X:%d", u, e->second); line += part;
        }
        std::fprintf(out, "%s\n", line.c_str());
        for (auto& [o, dr] : drawings) if (dr.bitmap) FPDFBitmap_Destroy(dr.bitmap);
        FPDFText_ClosePage(t); FPDF_ClosePage(p);
    }
    std::fclose(out); std::printf("%s %d glyphs\n", argv[1], next);
}
