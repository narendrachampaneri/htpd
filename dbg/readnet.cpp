// reads pictures (claimed code in hex, picture in hex) and prints what htpd::signs::read says
#include <cstdio>
#include <iostream>
#include <string>
#include "htpd/signs.hpp"
int main() { std::string claim, hex; while (std::cin >> claim >> hex) { htpd::signs::Picture p{}; for (std::size_t i = 0; i < p.size(); ++i) p[i] = static_cast<std::uint8_t>(std::stoi(hex.substr(2 * i, 2), nullptr, 16)); const auto r = htpd::signs::read(p, static_cast<char32_t>(std::stoul(claim, nullptr, 16))); std::printf("%X %d\n", static_cast<unsigned>(r.sign), r.letter); } }
