#include <cstdio>
#include "htpd/pdf_reader.hpp"
int main(int argc, char** argv) {
    for (int a = 1; a < argc; ++a) {
        auto doc = htpd::PdfDocument::open(argv[a]);
        if (!doc) continue;
        for (int p = 0; p < doc->page_count(); ++p) {
            auto page = doc->read_page(p);
            if (!page || page->skipped_hidden == 0) continue;
            float x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
            for (const auto& g : page->glyphs) { x0 = std::min(x0, g.x0); x1 = std::max(x1, g.x1); y0 = std::min(y0, g.y0); y1 = std::max(y1, g.y1); }
            const auto& t = page->user_to_display;
            std::printf("%s p%d size %.0f x %.0f turned %d hidden %zu glyphs %zu box %.0f %.0f %.0f %.0f  affine %.2f %.2f %.2f %.2f %.0f %.0f\n", argv[a], p + 1, page->width, page->height, page->turned, page->skipped_hidden, page->glyphs.size(), x0, y0, x1, y1, t.a, t.b, t.c, t.d, t.e, t.f);
        }
    }
}
