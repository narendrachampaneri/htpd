#include <cstdio>
#include <cstdlib>
#include "htpd/pdf_reader.hpp"
#include "htpd/layout.hpp"
using namespace htpd;
int main(int argc, char** argv) {   // style FILE from-page to-page: every line with its style
    auto doc = PdfDocument::open(argv[1]); if (!doc) return 1;
    for (int p = std::atoi(argv[2]) - 1; p < std::atoi(argv[3]); ++p) { auto page = doc->read_page(p); if (!page) continue;
        for (const Line& l : build_lines(*page)) std::printf("p%d y%.0f size %.2f bold %d font %d x %.0f-%.0f [%s]\n", p + 1, l.baseline, l.size, l.bold, l.font, l.x0, l.x1, l.text.substr(0, 90).c_str()); }
}
