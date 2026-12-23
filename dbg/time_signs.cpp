// how long the network that reads signs takes for one picture
#include <chrono>
#include <cstdio>
#include "htpd/signs.hpp"
int main() { htpd::signs::Picture p{}; for (int r = 6; r < 18; ++r) for (int c = 3; c < 14; ++c) if ((r * c) % 3 == 0 || r == 9 || c == 7) p[static_cast<std::size_t>(r * 24 + c)] = static_cast<std::uint8_t>(100 + r * c % 156);
  auto t0 = std::chrono::steady_clock::now(); htpd::signs::look(p); auto t1 = std::chrono::steady_clock::now(); double s = 0; for (int i = 0; i < 4000; ++i) { p[200] = static_cast<std::uint8_t>(i); s += htpd::signs::look(p)[static_cast<std::size_t>(i % 200)].second; } auto t2 = std::chrono::steady_clock::now();
  std::printf("first %.2f ms, then %.1f us each (%.4f)\n", std::chrono::duration<double>(t1 - t0).count() * 1e3, std::chrono::duration<double>(t2 - t1).count() / 4000 * 1e6, s); }
