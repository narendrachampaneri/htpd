// probe FILE.pdf : what the network says of each different character
#include <algorithm>
#include <cstdio>
#include <format>
#include <string>
#include "htpd/pdf_reader.hpp"
#include "htpd/signs.hpp"
static std::string u8(char32_t c) {
    std::string s;
    if (c < 0x20) return std::format("<{:x}>", (unsigned)c);
    if (c < 0x80) s += (char)c;
    else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
    else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
    return s;
}
int main(int argc, char** argv) {
    auto pdf = htpd::PdfDocument::open(argv[1]);
    if (!pdf) { std::puts("cannot open"); return 1; }
    const bool nocode = argc > 2;   // judge all as if they had no code
    for (int p = 0; p < pdf->page_count(); ++p) {
        auto cs = pdf->drawn_characters(p);
        if (!cs) continue;
        int k = 0;
        for (auto& c : *cs) {
            ++k;
            if (!c.picture) { if (c.code == 0) std::puts(std::format("{} {} {:x} -", p, c.font, 0).c_str()); continue; }
            auto l = htpd::signs::look(*c.picture);
            auto r = htpd::signs::judge(l, nocode ? 0 : c.code);
            std::ranges::sort(l, [](auto& a, auto& b) { return a.second > b.second; });
            std::string s = std::format("{} {} {:04x} {} ->", p, c.font, (unsigned)c.code, u8(c.code));
            for (int i = 0; i < 4; ++i) s += std::format(" {}:{:.3f}", l[i].first ? u8(l[i].first) : "OTHER", l[i].second);
            if (r.sign) s += std::format("  SIGN {}", u8(r.sign));
            if (r.letter) s += "  letter";
            std::puts(s.c_str());
        }
    }
}
