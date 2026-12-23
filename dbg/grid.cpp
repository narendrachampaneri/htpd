#include <chrono>
#include <cstdio>
#include <random>
#include "htpd/figures.hpp"
using namespace htpd;
int main() {
    const auto time = [](const char* name, const std::vector<Box>& b) {
        const auto t = std::chrono::steady_clock::now(); const auto g = group_boxes(b, 8);
        std::size_t groups = 0; for (std::size_t i = 0; i < g.size(); ++i) groups += g[i] == i;
        std::printf("%-46s %7zu boxes %6zu groups %.3f s\n", name, b.size(), groups, std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count()); };
    std::mt19937 r(3); std::uniform_real_distribution<float> u(0, 1);
    std::vector<Box> b;
    for (int i = 0; i < 5000; ++i) { const float x = 600.f * i / 5000; b.push_back({x, 0, x, 700}); }
    for (int i = 0; i < 5000; ++i) { const float y = 700.f * i / 5000; b.push_back({0, y, 600, y}); }
    time("grid of 5000 x 5000 lines", b);
    b.clear(); for (int i = 0; i < 5000; ++i) { const float x = 600.f * i / 5000; b.push_back({x, 0, x, 700 - i * .01f}); }
    for (int i = 0; i < 5000; ++i) { const float y = 600.f * i / 5000; b.push_back({0, y, 600, y}); }
    time("the same, lines of different length", b);
    b.clear(); for (int i = 0; i < 400000; ++i) { const float x = 600 * u(r), y = 700 * u(r); b.push_back({x, y, x + 2, y + 2}); }
    time("points over the whole page", b);
    b.clear(); for (int i = 0; i < 400000; ++i) { const float x = 600 * u(r), y = 3 * u(r); b.push_back({x, y, x + 2 * u(r), y + 20 * u(r)}); }
    time("points in a flat band", b);
}
