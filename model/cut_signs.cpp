// Prints what the characters of a PDF look like, for the training of the signs (model/signs_data.py):
//
//   cut_signs FILE.pdf
//
//   SHAPE <font> <code> <sign> <picture>   numbered from 0. The code is 0 when the PDF has none; the sign is what the
//                                          converter would write in its place, 0 for nothing (codes in hex). The
//                                          picture: 24 x 24 bytes in hex, "-" when it shows nothing or not all of it
//   PAGE <number> <number> ...             the characters of a page, in the order of the PDF
#include <cstdio>
#include <format>
#include <map>
#include <string>
#include <tuple>

#include "htpd/pdf_reader.hpp"

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fputs("usage: cut_signs FILE.pdf\n", stderr);
        return 2;
    }
    const auto pdf = htpd::PdfDocument::open(argv[1]);
    if (!pdf) {
        std::fprintf(stderr, "%s\n", pdf.error().message.c_str());
        return 1;
    }
    std::map<std::tuple<std::string, char32_t, std::array<int, 4>>, int> numbers;
    int next = 0;
    for (int index = 0; index < pdf->page_count(); ++index) {
        const auto characters = pdf->drawn_characters(index);
        if (!characters) continue;   // a damaged page
        std::string page = "PAGE";
        for (const htpd::DrawnCharacter& c : *characters) {
            const auto [known, fresh] = numbers.try_emplace({c.font, c.code, c.box}, next);
            if (fresh || c.code == 0) {
                known->second = next++;
                std::string font = c.font.empty() ? "?" : c.font, picture = "-";
                for (char& letter : font) {
                    if (static_cast<unsigned char>(letter) <= ' ') letter = '_';
                }
                char32_t sign = 0;
                if (c.picture) {
                    sign = htpd::signs::read(*c.picture, c.code).sign;
                    picture.clear();
                    for (const std::uint8_t ink : *c.picture) picture += std::format("{:02x}", ink);
                }
                std::puts(std::format("SHAPE {} {:x} {:x} {}", font, static_cast<unsigned>(c.code),
                                      static_cast<unsigned>(sign), picture).c_str());
            }
            page += std::format(" {}", known->second);
        }
        std::puts(page.c_str());
    }
    return 0;
}
