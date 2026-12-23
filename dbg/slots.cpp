// for every PDF: lines in the page bands that repeat (digits ignored) on 3+ pages of one parity and are still there after the furniture step
#include <cstdio>
#include <map>
#include <set>
#include "htpd/pdf_reader.hpp"
#include "htpd/layout.hpp"
#include "htpd/furniture.hpp"
using namespace htpd;
int main(int argc, char** argv) {
    for (int a = 1; a < argc; ++a) {
        auto doc = PdfDocument::open(argv[a]); if (!doc) continue;
        std::vector<std::vector<Line>> pages; std::vector<float> h;
        for (int p = 0; p < doc->page_count(); ++p) { auto page = doc->read_page(p); if (!page) { pages.emplace_back(); h.push_back(0); continue; } pages.push_back(build_lines(*page)); h.push_back(page->height); }
        const auto r = remove_furniture(pages, h, {});
        std::map<std::string, std::set<std::size_t>> on; std::map<std::string, std::string> sample;
        for (std::size_t p = 0; p < pages.size(); ++p) for (const Line& l : pages[p]) {
            const float c = (l.y0 + l.y1) / 2; if (h[p] <= 0 || (c > 0.09f * h[p] && c < 0.91f * h[p]) || l.text.size() < 2) continue;
            const std::string k = furniture_key(l.text); on[k].insert(p); sample[k] = l.text;
        }
        for (const auto& [k, s] : on) if (s.size() >= 3) {
            std::size_t odd = 0; for (auto p : s) odd += p % 2;
            std::printf("%s pages %zu left-over [%s] on %zu pages (%zu of them even-numbered) removed %zu\n", argv[a], pages.size(), sample[k].substr(0, 60).c_str(), s.size(), odd, r.removed_lines);
        }
    }
}
