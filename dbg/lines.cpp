#include <cstdio>
#include <cstdlib>
#include "htpd/pdf_reader.hpp"
#include "htpd/layout.hpp"
#include "htpd/furniture.hpp"
using namespace htpd;
int main(int argc, char** argv) {
    auto doc = PdfDocument::open(argv[1]);
    if (!doc) return 1;
    const float top = argc > 2 ? std::atof(argv[2]) : 45;
    std::vector<std::vector<Line>> pages; std::vector<float> heights;
    for (int p = 0; p < doc->page_count(); ++p) {
        auto page = doc->read_page(p); if (!page) { pages.emplace_back(); heights.push_back(0); continue; }
        pages.push_back(build_lines(*page)); heights.push_back(page->height);
        for (const Line& l : pages.back()) if (l.baseline < top || l.baseline > page->height - top) std::printf("p%d h%.0f base %.2f y %.1f-%.1f x %.0f-%.0f size %.1f fig %d [%s] key[%s]\n", p + 1, page->height, l.baseline, l.y0, l.y1, l.x0, l.x1, l.size, l.figure, l.text.substr(0, 60).c_str(), furniture_key(l.text).substr(0, 40).c_str());
    }
    const auto r = remove_furniture(pages, heights, {});
    std::printf("removed %zu lines, %zu patterns\n", r.removed_lines, r.patterns.size());
}
