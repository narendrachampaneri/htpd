// every page of each PDF: are the groups of its shapes and pictures the same with the old and the new way? how long does each take?
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <numeric>
#include "htpd/figures.hpp"
#include "htpd/pdf_reader.hpp"
using namespace htpd;
static bool near(const Box& a, const Box& b, float gap) { return a.x0 - gap <= b.x1 && b.x0 - gap <= a.x1 && a.y0 - gap <= b.y1 && b.y0 - gap <= a.y1; }
static std::vector<std::size_t> old_way(const std::vector<Box>& boxes, float gap) {   // the loop of the version before
    std::vector<std::size_t> parent(boxes.size()); std::iota(parent.begin(), parent.end(), 0);
    const auto root = [&](std::size_t i) { while (parent[i] != i) i = parent[i] = parent[parent[i]]; return i; };
    std::vector<std::size_t> order(boxes.size()); std::iota(order.begin(), order.end(), 0);
    std::ranges::sort(order, [&](std::size_t a, std::size_t b) { return boxes[a].y0 < boxes[b].y0; });
    for (std::size_t a = 0; a < order.size(); ++a) { const Box& A = boxes[order[a]];
        for (std::size_t b = a + 1; b < order.size() && boxes[order[b]].y0 <= A.y1 + gap; ++b) if (near(A, boxes[order[b]], gap)) parent[root(order[a])] = root(order[b]); }
    std::vector<std::size_t> first(boxes.size(), boxes.size()), group(boxes.size());
    for (std::size_t i = 0; i < boxes.size(); ++i) { auto& f = first[root(i)]; f = std::min(f, i); group[i] = f; }
    return group;
}
int main(int argc, char** argv) {
    using clock = std::chrono::steady_clock;
    for (int a = 1; a < argc; ++a) {
        auto doc = PdfDocument::open(argv[a]); if (!doc) continue;
        double t_old = 0, t_new = 0; std::size_t pages = 0, different = 0, most = 0;
        for (int p = 0; p < doc->page_count(); ++p) {
            auto page = doc->read_page(p); if (!page) continue;
            ++pages; most = std::max(most, page->paths.size());
            for (const auto* boxes : {&page->images, &page->paths}) {
                auto t = clock::now(); const auto g = group_boxes(*boxes, 8); t_new += std::chrono::duration<double>(clock::now() - t).count();
                t = clock::now(); const auto o = old_way(*boxes, 8); t_old += std::chrono::duration<double>(clock::now() - t).count();
                different += g != o;
                if (g != o) { std::size_t inverted = 0, shown = 0; for (const Box& b : *boxes) inverted += b.x1 < b.x0 || b.y1 < b.y0;
                    std::printf("  p%d %zu boxes, %zu turned inside out, page %.1f x %.1f\n", p + 1, boxes->size(), inverted, page->width, page->height);
                    for (std::size_t i = 0; i < g.size() && shown < 3; ++i) if (g[i] != o[i]) { const Box& b = (*boxes)[i]; ++shown; std::printf("     box %zu: old group %zu new group %zu  [%.3f %.3f %.3f %.3f]\n", i, o[i], g[i], b.x0, b.y0, b.x1, b.y1); } }
            }
        }
        std::printf("%.3f %.3f %zu %zu %zu %s\n", t_old, t_new, pages, different, most, argv[a]); std::fflush(stdout);
    }
}
