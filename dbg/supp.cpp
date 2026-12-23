#include <cstdio>
#include "htpd/headings.hpp"
using namespace htpd;
static Line L(std::string t, float y, float size, bool bold) { Line l; l.text = std::move(t); l.baseline = y; l.size = size; l.bold = bold; l.x0 = 72; l.origin_x = 72; l.x1 = 72 + 0.55f * size * l.text.size(); l.y0 = y - 0.7f * size; l.y1 = y + 0.2f * size; return l; }
int main() {
    std::vector<Line> v; float y = 100;
    auto add = [&](std::string t, float s = 10, bool b = false) { v.push_back(L(std::move(t), y, s, b)); y += 1.4f * s; };
    auto sec = [&](std::string t) { add(std::move(t), 14, true); for (int k = 0; k < 6; ++k) add("Body text line that reaches the right margin of the page, as most lines do here."); };
    sec("Introduction"); sec("Results"); add("References", 14, true);
    for (int k = 1; k <= 9; ++k) { add(std::to_string(k) + ". Smith J, Jones K. A paper about topic " + std::to_string(k)); add("in a journal with its year"); }
    sec("1 More tables"); sec("2 More figures"); sec("3 More tests");
    std::printf("title at line %d of %zu, 30%% = %zu\n", 14, v.size(), v.size() * 3 / 10);
    for (const auto& h : detect_headings(v, {}, {}).headings) std::printf("%d [%s] line %zu\n", h.level, h.title.c_str(), h.line_index);
}
