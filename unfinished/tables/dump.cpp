// dump PDF [page|0] [stage raw|cols|order] : the lines of the pages with their places, as the converter sees them
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "htpd/columns.hpp"
#include "htpd/furniture.hpp"
#include "htpd/layout.hpp"
#include "htpd/order.hpp"
#include "htpd/pdf_reader.hpp"
#include "htpd/sections.hpp"
#include "htpd/styles.hpp"
#include "htpd/tables.hpp"
#include "htpd/tags.hpp"
using namespace htpd;
int main(int argc, char** argv) {
    const int only = argc > 2 ? std::atoi(argv[2]) : 0;
    const std::string stage = argc > 3 ? argv[3] : "order";
    auto opened = PdfDocument::open(argv[1]);
    if (!opened) return 1;
    const PdfDocument& doc = *opened;
    const int n = doc.page_count();
    std::vector<std::vector<Line>> pages(n);
    std::vector<float> heights(n), widths(n);
    std::vector<std::vector<Rule>> rules(n);
    std::vector<std::vector<Box>> frames(n);
    TagReport tags;
    for (int p = 0; p < n; ++p) {
        auto page = doc.read_page(p, false);
        if (!page) continue;
        heights[p] = page->height;
        widths[p] = page->width;
        for (const Box& box : page->paths)
            if (box.width() >= 40 && box.height() >= 18 && frames[p].size() < 400) frames[p].push_back(box);
        pages[p] = build_tagged_lines(*page, tags).lines;
        if (page->rules.size() >= 4 || std::getenv("RULES")) rules[p] = page->rules;
    }
    const auto fonts = doc.fonts();
    const Producer producer = classify_producer(doc.meta().creator, doc.meta().producer);
    StyleOptions so;
    so.page_count = n;
    StyleSheet styles = build_style_sheet(pages, heights, fonts, producer, so);
    FurnitureOptions fo;
    fo.styles = &styles;
    fo.producer = producer;
    if (!std::getenv("KEEP")) remove_furniture(pages, heights, fo);
    std::int32_t id = kLatticeTableId;
    std::vector<bool> changed(n);
    for (int p = 0; p < n; ++p) {
        if (stage == "raw") continue;
        if (rules[p].size() >= 4) {
            const auto r = find_lattice_tables(pages[p], rules[p], id);
            if (r.tables || r.left) std::printf("(page %d: %zu lattice tables, %zu grids left)\n", p + 1, r.tables, r.left);
        }
        std::vector<char> code;
        for (const Line& l : pages[p]) code.push_back(l.font < fonts.size() && fonts[l.font].monospace);
        const auto mono = monospace_table_rows(pages[p], code);
        for (std::size_t i = 0; i < code.size(); ++i) code[i] = code[i] && !mono[i];
        mark_table_columns(pages[p], code);
        if (!std::getenv("NOSTORED") && (!only || p + 1 == only)) find_stored_tables(pages[p], id);
        if (stage == "cols") continue;
        OrderOptions oo;
        oo.styles = &styles;
        oo.fonts = fonts;
        oo.frames = frames[p];
        oo.page_width = widths[p];
        oo.page_height = heights[p];
        OrderReport rep;
        changed[p] = order_page(pages[p], oo, rep);
    }
    for (int p = 0; p < n; ++p) {
        if (only && p + 1 != only) continue;
        std::printf("=== page %d  %.0f x %.0f  rules %zu%s\n", p + 1, widths[p], heights[p], rules[p].size(), changed[p] ? "  ORDER CHANGED" : "");
        if (std::getenv("RULES"))
            for (const Rule& r : rules[p]) std::printf("   rule %s x %.1f-%.1f y %.1f-%.1f w %.2f\n", r.horizontal() ? "h" : "v", r.x0, r.x1, r.y0, r.y1, r.width);
        for (std::size_t i = 0; i < pages[p].size(); ++i) {
            const Line& l = pages[p][i];
            std::string t;
            std::size_t g = 0, k = 0;
            for (std::size_t c = 0; c < l.text.size(); ++c) {
                if (l.text[c] != ' ') { t += l.text[c]; continue; }
                const bool gap = g < l.gaps.size() && l.gaps[g] == c;
                if (gap) ++g;
                const float w = k < l.space_begin.size() ? l.space_end[k] - l.space_begin[k] : -1;
                char buf[64];
                if (gap) std::snprintf(buf, sizeof buf, " |%.0f-%.0f| ", l.space_begin.size() > k ? l.space_begin[k] : -1.f, l.space_end.size() > k ? l.space_end[k] : -1.f);
                else if (w > 0.6f * std::max(l.size, 1.f)) std::snprintf(buf, sizeof buf, " ~%.0f-%.0f~ ", l.space_begin[k], l.space_end[k]);
                else std::snprintf(buf, sizeof buf, " ");
                t += buf;
                ++k;
            }
            std::printf("%3zu y%6.1f x%6.1f-%6.1f s%4.1f%s%s%s%s f%d %s\n", i, l.baseline, l.x0, l.x1, l.size, l.bold ? "b" : " ", l.table ? "T" : " ", l.continues ? (l.continues == 1 ? "^" : "v") : " ", l.cells.empty() ? "" : "C", l.font, t.c_str());
        }
    }
}
