// HTPD tests. No external framework: a few macros and a list of functions.
//
//   make test            (or: ctest, when built with CMake)
//   build/htpd_tests layout     runs only the tests whose name contains "layout"
//
// The macros are in harness.hpp; the tests of `htpd ask` are in test_ask.cpp.
//
// Unit tests build their input in memory. The end-to-end tests at the bottom
// convert the synthetic PDFs in tests/data with the real PDF library.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <initializer_list>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "htpd/bundle_writer.hpp"
#include "htpd/columns.hpp"
#include "htpd/contents.hpp"
#include "htpd/converter.hpp"
#include "htpd/furniture.hpp"
#include "htpd/headings.hpp"
#include "htpd/layout.hpp"
#include "htpd/figures.hpp"
#include "htpd/links.hpp"
#include "htpd/markdown_writer.hpp"
#include "htpd/ocr.hpp"
#include "htpd/order.hpp"
#include "htpd/pdf_reader.hpp"
#include "htpd/png.hpp"
#include "htpd/sections.hpp"
#include "htpd/sha256.hpp"
#include "htpd/signs.hpp"
#include "htpd/structure.hpp"
#include "htpd/styles.hpp"
#include "htpd/tables.hpp"
#include "htpd/tags.hpp"
#include "htpd/text.hpp"
#include "htpd/words.hpp"
#include "harness.hpp"

namespace fs = std::filesystem;
using namespace htpd;

namespace {

// ---- helpers --------------------------------------------------------------

// Puts `s` on a page as glyphs: each character 0.5 em wide, 0.55 em apart.
void put_text(PageText& page, std::string_view s, float x, float baseline, float size = 10,
              bool bold = false) {
    for (std::size_t i = 0; i < s.size();) {
        const char32_t cp = text::decode_utf8(s, i);
        Glyph g;
        if (cp == U' ') {
            g.cp = U' ';
            g.is_space = true;
        } else {
            g.cp = cp;
            g.origin_x = x;
            g.x0 = x;
            g.x1 = x + 0.5f * size;
            g.y0 = baseline - 0.7f * size;
            g.y1 = baseline + 0.2f * size;
            g.baseline = baseline;
            g.size = size;
            g.bold = bold;
        }
        page.glyphs.push_back(g);
        x += 0.55f * size;
    }
}

Line make_line(int page, std::string text, float baseline, float size = 10, bool bold = false,
               float x0 = 72) {
    Line line;
    line.page = page;
    line.text = std::move(text);
    line.baseline = baseline;
    line.size = size;
    line.bold = bold;
    line.x0 = x0;
    line.origin_x = x0;
    line.x1 = x0 + 0.55f * size * static_cast<float>(line.text.size());
    line.y0 = baseline - 0.7f * size;
    line.y1 = baseline + 0.2f * size;
    return line;
}

std::string read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream os;
    os << in.rdbuf();
    return os.str();
}

fs::path fresh_temp_dir(const char* name) {
    const fs::path dir = fs::temp_directory_path() / "htpd_tests" / name;
    fs::remove_all(dir);
    return dir;
}

std::vector<std::string> titles(const std::vector<Heading>& headings) {
    std::vector<std::string> out;
    for (const Heading& h : headings) out.push_back(h.title);
    return out;
}

// Every "](target.md)" link in `markdown` must point at an existing file.
std::size_t count_broken_links(const fs::path& file, const std::string& markdown) {
    std::size_t broken = 0;
    for (std::size_t pos = 0; (pos = markdown.find("](", pos)) != std::string::npos;) {
        pos += 2;
        const std::size_t end = markdown.find(')', pos);
        if (end == std::string::npos) break;
        const std::string target = markdown.substr(pos, end - pos);
        if (target.ends_with(".md") && !fs::exists(file.parent_path() / target)) ++broken;
    }
    return broken;
}

// ---- text -------------------------------------------------------------------

TEST(utf8_round_trip) {
    std::string s;
    for (char32_t cp : {U'A', char32_t{0xB0}, char32_t{0x20AC}, char32_t{0x1F600}}) text::append_utf8(s, cp);
    CHECK_EQ(s, std::string("A\xC2\xB0\xE2\x82\xAC\xF0\x9F\x98\x80"));
    std::size_t i = 0;
    CHECK(text::decode_utf8(s, i) == U'A');
    CHECK(text::decode_utf8(s, i) == 0xB0);
    CHECK(text::decode_utf8(s, i) == 0x20AC);
    CHECK(text::decode_utf8(s, i) == 0x1F600);
    CHECK_EQ(i, s.size());

    const std::string broken = "a\xE2\x82";   // truncated sequence must not run past the end
    std::size_t j = 1;
    CHECK(text::decode_utf8(broken, j) == 0xFFFD);
    CHECK_EQ(j, std::size_t{2});

    const std::string overlong = "\xC0\xAF";  // "/" encoded in two bytes is not valid UTF-8
    std::size_t k = 0;
    CHECK(text::decode_utf8(overlong, k) == 0xFFFD);
}

TEST(utf16_to_utf8) {
    // "5 °C" + U+1F600 as a surrogate pair, then the terminator
    const unsigned char bytes[] = {'5', 0, ' ', 0, 0xB0, 0, 'C', 0, 0x3D, 0xD8, 0x00, 0xDE, 0, 0, 'x', 0};
    CHECK_EQ(text::utf16le_to_utf8(bytes), std::string("5 \xC2\xB0" "C\xF0\x9F\x98\x80"));
}

TEST(text_normalisation) {
    CHECK_EQ(text::collapse_spaces("  a \t b\n\nc  "), std::string("a b c"));
    CHECK_EQ(text::skeleton("5.2.1  Clock-Tree (PLL)"), std::string("521clocktreepll"));
    CHECK_EQ(text::skeleton("Limits \xE2\x80\x93 85 \xC2\xB0" "C"), std::string("limits85c"));   // dash, degree sign
    CHECK_EQ(text::slugify("2.1.1 Limits & Ratings!"), std::string("2-1-1-limits-ratings"));
    CHECK_EQ(text::slugify("\xE0\xAA\x97"), std::string("section"));   // nothing ASCII left
    CHECK_EQ(text::md_link_text("a [b] c"), std::string("a \\[b\\] c"));
    CHECK(text::ends_with_sentence_punct("done. "));
    CHECK(!text::ends_with_sentence_punct("not done"));
}

TEST(yaml_and_file_name_text_is_always_safe) {
    CHECK_EQ(text::yaml_quote("a \"b\" \\ c\n"), std::string("\"a \\\"b\\\" \\\\ c\\n\""));
    // A stray control byte (U+0092, common in badly made PDFs) and a line separator.
    CHECK_EQ(text::yaml_quote("it\xC2\x92s\xE2\x80\xA8ok"), std::string("\"it\\x92s\\u2028ok\""));
    // Bytes that are not UTF-8 at all become U+FFFD instead of breaking the file.
    CHECK_EQ(text::yaml_quote("a\xFF" "b"), std::string("\"a\xEF\xBF\xBD" "b\""));
    CHECK_EQ(text::sanitize_utf8("ma\x07nual\xFF.pdf"), std::string("manual\xEF\xBF\xBD.pdf"));
}

TEST(sha256_known_vectors) {
    const auto hex = [](std::string_view s) {
        Sha256 h;
        h.update({reinterpret_cast<const std::uint8_t*>(s.data()), s.size()});
        return to_hex(h.finish());
    };
    CHECK_EQ(hex(""), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    CHECK_EQ(hex("abc"), std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    Sha256 million;
    const std::string chunk(1000, 'a');
    for (int i = 0; i < 1000; ++i) {
        million.update({reinterpret_cast<const std::uint8_t*>(chunk.data()), chunk.size()});
    }
    CHECK_EQ(to_hex(million.finish()),
             std::string("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
}

// ---- layout -----------------------------------------------------------------

TEST(layout_builds_lines) {
    PageText page;
    put_text(page, "First line here", 72, 100);
    put_text(page, "Second line", 72, 113);
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 2);
    CHECK_EQ(lines[0].text, std::string("First line here"));
    CHECK_EQ(lines[1].text, std::string("Second line"));
    CHECK(lines[0].size == 10.0f && !lines[0].bold);
}

TEST(layout_keeps_superscript_on_the_line) {
    PageText page;
    put_text(page, "Area 5 m", 72, 100);
    put_text(page, "2", 72 + 8 * 5.5f, 96, 6);        // raised, smaller
    put_text(page, " total", 72 + 9 * 5.5f, 100);
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 1);
    CHECK_EQ(lines[0].text, std::string("Area 5 m\u00B2 total"));   // m²: the 2 stays raised
    CHECK(lines[0].size == 10.0f);
}

TEST(layout_writes_raised_and_lowered_numbers_as_such) {
    // "-2^31 <= X" as an Arm manual sets it: the 31 is 80 % high and raised.
    PageText page;
    put_text(page, "-2", 72, 129.27f, 9);
    put_text(page, "31", 72 + 2 * 4.95f, 124.77f, 7.2f);
    put_text(page, " <= X", 72 + 2 * 4.95f + 2 * 3.96f, 129.27f, 9);
    auto lines = build_lines(page);
    REQUIRE(lines.size() == 1);
    CHECK_EQ(lines[0].text, std::string("-2\u00B3\u00B9 <= X"));   // -2³¹ <= X

    // A negative exponent; and a lowered index: H₂O.
    PageText page2;
    put_text(page2, "s", 72, 100);
    put_text(page2, "-1", 72 + 5.5f, 96, 6);
    put_text(page2, " and H", 72 + 5.5f + 6.6f, 100);
    put_text(page2, "2", 72 + 5.5f + 6.6f + 6 * 5.5f, 102, 6);
    put_text(page2, "O", 72 + 5.5f + 6.6f + 6 * 5.5f + 3.3f, 100);
    lines = build_lines(page2);
    REQUIRE(lines.size() == 1);
    CHECK_EQ(lines[0].text, std::string("s\u207B\u00B9 and H\u2082O"));   // s⁻¹ and H₂O

    // A raised group with a letter that has no raised form stays as it is.
    PageText page3;
    put_text(page3, "Brand", 72, 100);
    put_text(page3, "TM", 72 + 5 * 5.5f, 96, 6);
    put_text(page3, " and 4", 72 + 5 * 5.5f + 6.6f, 100);
    put_text(page3, "th", 72 + 5 * 5.5f + 6.6f + 6 * 5.5f, 96, 6);
    lines = build_lines(page3);
    REQUIRE(lines.size() == 1);
    CHECK_EQ(lines[0].text, std::string("BrandTM and 4th"));

    // A sign alone in the small font of the indices is an operator, not an index:
    // "tSCKD - tSCKDQS" (the letters lowered, the minus lowered too).
    PageText page4;
    put_text(page4, "t", 72, 100);
    put_text(page4, "SCKD - ", 77.5f, 102, 6);                // spaces before and after the minus
    put_text(page4, "t", 77.5f + 7 * 3.3f, 100);
    lines = build_lines(page4);
    REQUIRE(lines.size() == 1);
    CHECK(lines[0].text.contains("-"));
    CHECK(!lines[0].text.contains("\u208B"));
}

TEST(layout_keeps_a_high_raised_mark_on_the_line) {
    // "Cortex®-M33" as a datasheet sets it: the mark is raised by more than
    // half the font size (more than the baseline tolerance), small, and
    // directly after the word.
    PageText page;
    put_text(page, "Cortex", 72, 394.17f, 9);           // ends at x = 72 + 6 * 4.95
    put_text(page, "\u00AE", 72 + 6 * 4.95f, 389.37f, 6);
    put_text(page, "-M33 core", 72 + 6 * 4.95f + 3.3f, 394.17f, 9);
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 1);
    CHECK_EQ(lines[0].text, std::string("Cortex\u00AE-M33 core"));
    CHECK(std::fabs(lines[0].baseline - 394.17f) < 0.01f);
}

TEST(layout_small_text_on_the_next_line_stays_a_new_line) {
    // A smaller note that starts again at the left margin is a new line,
    // even when it lies close below.
    PageText page;
    put_text(page, "Main text of the cell", 72, 100, 9);
    put_text(page, "small note", 72, 105, 6);
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 2);
    // and small text far to the right on another baseline is not a raised mark
    PageText page2;
    put_text(page2, "Value", 72, 100, 9);
    put_text(page2, "x", 72 + 5 * 4.95f + 30, 95, 6);
    REQUIRE(build_lines(page2).size() == 2);
}

TEST(layout_marks_column_gaps) {
    PageText page;
    put_text(page, "Bus voltage", 72, 100, 9, true);
    put_text(page, "200", 250, 100, 9, true);
    put_text(page, "480", 320, 100, 9, true);
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 1);
    CHECK_EQ(lines[0].text, std::string("Bus voltage 200 480"));
    CHECK_EQ(lines[0].gaps.size(), std::size_t{2});
    CHECK(lines[0].bold);
    CHECK_EQ(row_text(lines[0]), std::string("Bus voltage | 200 | 480"));
}

TEST(layout_adds_a_space_where_the_pdf_has_only_a_gap) {
    PageText page;
    put_text(page, "left", 72, 100);              // ends at x = 93.5
    put_text(page, "right", 72 + 4 * 5.5f + 14, 100);   // 1.4 em further on, no space character
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 1);
    CHECK_EQ(lines[0].text, std::string("left right"));
    CHECK(lines[0].gaps.empty());                 // a word gap, not a column gap
}

TEST(layout_finds_word_spaces_in_indian_scripts) {
    // Hindi letters of a word touch; between words the PDF has only a small gap.
    PageText page;
    const std::u32string word1 = U"के";        // के
    const std::u32string word2 = U"उप";        // उप
    float x = 72;
    for (const char32_t c : word1) {
        page.glyphs.push_back(Glyph{c, false, false, false, 0, x, 92, x + 5, 102, x, 100, 12});
        x += 5;
    }
    x += 2.9f;                                            // a quarter of the font size
    for (const char32_t c : word2) {
        page.glyphs.push_back(Glyph{c, false, false, false, 0, x, 92, x + 5, 102, x, 100, 12});
        x += 5;
    }
    page.glyphs.push_back(Glyph{0x0964, false, false, false, 0, x + 2.5f, 92, x + 5, 102, x + 2.5f, 100, 12});   // danda
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 1);
    CHECK_EQ(lines[0].text, std::string("के उप।"));   // no space before the danda
}

TEST(layout_remembers_how_wide_each_space_is) {
    PageText page;
    put_text(page, "ab", 72, 100);          // pen positions 72 and 77.5
    put_text(page, "cd", 72 + 33, 100);     // 'c' starts 27.5 pt after 'b' did
    put_text(page, " e", 72 + 44 - 5.5f, 100);   // an ordinary space, then 'e' at 116
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 1);
    CHECK_EQ(lines[0].text, std::string("ab cd e"));
    CHECK(std::fabs(lines[0].origin_x - 72.0f) < 0.01f);
    REQUIRE(lines[0].space_spans.size() == 2);    // one entry per space in the text
    CHECK(std::fabs(lines[0].space_spans[0] - 27.5f) < 0.01f);
    CHECK(std::fabs(lines[0].space_spans[1] - 5.5f) < 0.01f);
}

TEST(layout_starts_a_new_line_when_the_text_jumps_back) {
    // A table row whose right cell is stored before its left cell.
    PageText page;
    put_text(page, "200", 250, 100);
    put_text(page, "Bus voltage", 72, 100);   // same baseline, but far to the left of what came before
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 2);
    CHECK_EQ(lines[0].text, std::string("200"));
    CHECK_EQ(lines[1].text, std::string("Bus voltage"));
}

TEST(layout_takes_the_baseline_of_the_main_text) {
    PageText page;
    put_text(page, "1", 72, 96, 6);            // a raised footnote mark comes first
    put_text(page, "Footnote text", 76, 100);
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 1);
    CHECK_EQ(lines[0].text, std::string("1Footnote text"));
    CHECK(std::fabs(lines[0].baseline - 100.0f) < 0.01f);
    CHECK(std::fabs(lines[0].size - 10.0f) < 0.01f);
}

TEST(layout_sorts_a_page_that_is_stored_out_of_order) {
    PageText page;
    for (int i = 9; i >= 0; --i) {             // the bottom line is stored first
        put_text(page, "Line number " + std::to_string(i), 72, 100 + 12.0f * static_cast<float>(i));
    }
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 10);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        CHECK_EQ(lines[i].text, "Line number " + std::to_string(i));
    }
}

TEST(layout_keeps_the_order_of_two_columns) {
    PageText page;
    for (int i = 0; i < 6; ++i) put_text(page, "Left " + std::to_string(i), 72, 100 + 12.0f * static_cast<float>(i));
    for (int i = 0; i < 6; ++i) put_text(page, "Right " + std::to_string(i), 330, 100 + 12.0f * static_cast<float>(i));
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 12);
    CHECK_EQ(lines[5].text, std::string("Left 5"));    // the whole left column first
    CHECK_EQ(lines[6].text, std::string("Right 0"));
}

TEST(layout_expands_ligatures) {
    PageText page;
    put_text(page, "con\xEF\xAC\x81g", 72, 100);   // "con" + U+FB01 + "g"
    const auto lines = build_lines(page);
    REQUIRE(lines.size() == 1);
    CHECK_EQ(lines[0].text, std::string("config"));
}

// ---- furniture --------------------------------------------------------------

TEST(furniture_removes_repeating_headers_and_footers) {
    std::vector<std::vector<Line>> pages(5);
    const std::vector<float> heights(5, 792.0f);
    for (int p = 0; p < 5; ++p) {
        auto& page = pages[static_cast<std::size_t>(p)];
        page.push_back(make_line(p, "ACME Reference Manual", 40, 8));
        page.push_back(make_line(p, "Body text of page " + std::to_string(p + 1), 300));
        page.push_back(make_line(p, "Page " + std::to_string(p + 1) + " of 5", 760, 8));
    }
    pages[2].push_back(make_line(2, "ACME Reference Manual", 400));   // same words in the body stay

    const FurnitureReport report = remove_furniture(pages, heights);
    CHECK_EQ(report.removed_lines, std::size_t{10});
    REQUIRE(report.patterns.size() == 2);
    CHECK(report.patterns[0].top && !report.patterns[1].top);
    CHECK_EQ(pages[0].size(), std::size_t{1});
    REQUIRE(pages[2].size() == 2);
    CHECK_EQ(pages[2][1].text, std::string("ACME Reference Manual"));
}

TEST(furniture_keeps_text_that_only_repeats_at_the_top_of_some_pages) {
    // Small top margin: the first lines of the body lie inside the band too.
    std::vector<std::vector<Line>> pages(10);
    const std::vector<float> heights(10, 842.0f);
    const char* chapters[] = {"Abstract Commands", "Program Buffer", "System Bus Access", "Reset Control",
                              "Halt Control",      "Triggers",       "Registers",         "Security",
                              "Hardware",          "Glossary"};
    for (int p = 0; p < 10; ++p) {
        auto& page = pages[static_cast<std::size_t>(p)];
        // Running header: a different text on every page, but always "... | Page N".
        page.push_back(make_line(p, std::string(chapters[p]) + " | Page " + std::to_string(p + 1), 18, 8));
        // First body line: on three pages the header row of a table that continues.
        page.push_back(make_line(p, p % 3 == 0 ? "Field Description Access Reset"
                                               : "This page explains " + std::string(chapters[p]), 46));
        page.push_back(make_line(p, "More body text in the middle of page " + std::to_string(p + 1), 400));
        page.push_back(make_line(p, "The Debug Specification", 826, 8));
    }

    const FurnitureReport report = remove_furniture(pages, heights);
    CHECK_EQ(report.removed_lines, std::size_t{20});   // 10 headers + 10 footers, nothing else
    REQUIRE(report.patterns.size() == 2);
    CHECK_EQ(report.patterns[0].pages, std::size_t{10});
    CHECK_EQ(report.patterns[0].variants, std::size_t{10});
    CHECK_EQ(report.patterns[0].sample, std::string("Abstract Commands | Page 1"));
    for (const auto& page : pages) {
        REQUIRE(page.size() == 2);
    }
    CHECK_EQ(pages[0][0].text, std::string("Field Description Access Reset"));
    CHECK_EQ(pages[3][0].text, std::string("Field Description Access Reset"));
}

TEST(furniture_never_takes_the_only_text_of_a_page) {
    // Every page holds one sentence at the top, and all start with the same
    // two words. That is the content of the pages, not a running header.
    std::vector<std::vector<Line>> pages(12);
    const std::vector<float> heights(12, 842.0f);
    const char* words[] = {"offset interrupt field", "voltage timer reset", "bus clock frame", "packet status value",
                           "supply channel mode", "buffer memory signal", "address sample enable", "disable current bus",
                           "register field clock", "timer status frame", "channel value packet", "mode reset supply"};
    for (int p = 0; p < 12; ++p) {
        pages[static_cast<std::size_t>(p)].push_back(
            make_line(p, "Page " + std::to_string(p + 1) + " body text " + words[p], 50));
    }
    CHECK_EQ(remove_furniture(pages, heights).removed_lines, std::size_t{0});
    for (const auto& page : pages) CHECK_EQ(page.size(), std::size_t{1});
}

TEST(furniture_is_only_what_lies_at_the_page_edge) {
    // Every page starts with a line of ordinary text, and below it the same
    // table header on all pages. The header repeats, but text stands between
    // it and the page edge: it is content, not a running header.
    std::vector<std::vector<Line>> pages(10);
    const std::vector<float> heights(10, 842.0f);
    const char* openings[] = {"Abstract commands are optional", "The program buffer holds code",
                              "System bus access is direct",    "Reset control uses two bits",
                              "Halting works per hart",         "Triggers match on addresses",
                              "Registers are listed here",      "Security is left to the system",
                              "Hardware platforms may differ",  "Glossary of the terms used"};
    for (int p = 0; p < 10; ++p) {
        auto& page = pages[static_cast<std::size_t>(p)];
        page.push_back(make_line(p, openings[p], 30));
        page.push_back(make_line(p, "Field Description Access Reset", 46));
        page.push_back(make_line(p, "Body text in the middle of page " + std::to_string(p + 1), 400));
        page.push_back(make_line(p, "The Debug Specification", 826, 8));   // a real footer
    }
    const FurnitureReport report = remove_furniture(pages, heights);
    CHECK_EQ(report.removed_lines, std::size_t{10});   // the footers and nothing else
    REQUIRE(pages[4].size() == 3);
    CHECK_EQ(pages[4][1].text, std::string("Field Description Access Reset"));
}

TEST(furniture_needs_a_position_shared_by_many_pages) {
    // A sub-heading that repeats at the top of a few pages only, with no real header above it.
    std::vector<std::vector<Line>> pages(20);
    const std::vector<float> heights(20, 842.0f);
    for (int p = 0; p < 20; ++p) {
        auto& page = pages[static_cast<std::size_t>(p)];
        if (p < 5) page.push_back(make_line(p, "Synopsis", 40, 14, true));
        page.push_back(make_line(p, "Body text of page " + std::to_string(p + 1), 300));
    }
    CHECK_EQ(remove_furniture(pages, heights).removed_lines, std::size_t{0});
    CHECK_EQ(pages[0].size(), std::size_t{2});
}

TEST(furniture_in_short_documents_must_be_on_every_page) {
    // Two or three pages: a header must stand on every page (a web page saved
    // as PDF has its bar on each); on some pages only it stays.
    for (const std::size_t page_count : {std::size_t{2}, std::size_t{3}, std::size_t{4}}) {
        std::vector<std::vector<Line>> pages(page_count);
        const std::vector<float> heights(page_count, 792.0f);
        for (std::size_t p = 0; p < page_count; ++p) {
            pages[p].push_back(make_line(static_cast<int>(p), "Header", 40));
            pages[p].push_back(make_line(static_cast<int>(p), "Body of page " + std::string(p + 1, 'x'), 300));
        }
        CHECK_EQ(remove_furniture(pages, heights).removed_lines, page_count);
    }
    std::vector<std::vector<Line>> pages(3);
    const std::vector<float> heights(3, 792.0f);
    for (std::size_t p = 0; p < 3; ++p) {
        if (p < 2) pages[p].push_back(make_line(static_cast<int>(p), "Overview", 40));
        pages[p].push_back(make_line(static_cast<int>(p), "Body of page " + std::string(p + 1, 'x'), 300));
    }
    CHECK_EQ(remove_furniture(pages, heights).removed_lines, std::size_t{0});
    CHECK_EQ(furniture_key("Page 12 of 340"), std::string("page # of #"));
    CHECK_EQ(furniture_key("xii"), std::string("#"));
}

TEST(furniture_running_headers_with_a_page_number_on_empty_pages) {
    // A book: every chapter starts on a right-hand page; the left-hand page
    // before it is empty but for its running header with the page number.
    std::vector<std::vector<Line>> pages(8);
    const std::vector<float> heights(8, 792.0f);
    const char* chapters[] = {"SUMMARY", "TEST SETUP", "RESULTS", "CONCLUSIONS"};
    for (std::size_t p = 0; p < 8; ++p) {
        const int n = static_cast<int>(p);
        if (p % 2 == 0) {
            pages[p].push_back(make_line(n, "Chapter " + std::to_string(p / 2 + 1), 200, 20));
            pages[p].push_back(make_line(n, "Body text of the chapter " + std::to_string(p), 300));
        } else {
            pages[p].push_back(make_line(n, std::to_string(p + 1) + " CHAPTER " + std::to_string(p / 2 + 1) + ". " +
                                                chapters[p / 2], 40));
        }
    }
    const FurnitureReport r = remove_furniture(pages, heights);
    CHECK_EQ(r.removed_lines, std::size_t{4});
    for (std::size_t p = 1; p < 8; p += 2) CHECK(pages[p].empty());
    CHECK(!pages[0].empty());
}

TEST(furniture_keeps_a_line_glued_to_the_text_below_the_running_header) {
    // A register manual: under the real running header, each page starts
    // with a register heading, a section heading or the header row of a
    // table. The texts differ, but with digits ignored they repeat on many
    // pages. They stand right on top of the text below them; a running
    // header is set apart from it.
    std::vector<std::vector<Line>> pages(12);
    const std::vector<float> heights(12, 792.0f);
    for (int p = 0; p < 12; ++p) {
        auto& page = pages[static_cast<std::size_t>(p)];
        page.push_back(make_line(p, "HTPD-MCU-32 HARDWARE REFERENCE MANUAL", 30, 8));
        const std::string n = std::to_string(p / 3 + 2);   // a new chapter every three pages
        if (p % 3 == 0) {
            page.push_back(make_line(p, n + ".1 Register Map Summary", 71, 10.5f, true));
            page.push_back(make_line(p, "Offset Register Name Access Reset", 89, 8, true));
        } else if (p % 3 == 1) {
            page.push_back(make_line(p, "Register " + n + ".2.4" + std::to_string(p) + ": I2C_REG_" + n + " (Offset: 0x00A8)",
                                     71, 10.5f));
        } else {
            page.push_back(make_line(p, "Offset Register Name Access Reset", 71, 8, true));
        }
        page.push_back(make_line(p, "0x00" + n + " Control register of block " + n, p % 3 == 0 ? 105 : 89, 7.5f));
        page.push_back(make_line(p, "Body text in the middle of page " + n, 400, 7.5f));
        page.push_back(make_line(p, "CONFIDENTIAL Page " + std::to_string(p + 1), 768, 8));
    }
    const FurnitureReport report = remove_furniture(pages, heights);
    CHECK_EQ(report.removed_lines, std::size_t{24});   // the running header and the footer, nothing else
    CHECK_EQ(report.patterns.size(), std::size_t{2});
    CHECK_EQ(pages[0][0].text, std::string("2.1 Register Map Summary"));
    CHECK_EQ(pages[0][1].text, std::string("Offset Register Name Access Reset"));
    CHECK_EQ(pages[1][0].text, std::string("Register 2.2.41: I2C_REG_2 (Offset: 0x00A8)"));
    CHECK_EQ(pages[2][0].text, std::string("Offset Register Name Access Reset"));
}

TEST(furniture_on_every_page_stays_furniture_close_to_the_body) {
    // A web page printed to PDF: its bar is printed on top of the text of
    // every page, so it lies right above the first line of the body.
    std::vector<std::vector<Line>> pages(6);
    const std::vector<float> heights(6, 843.0f);
    const char* openings[] = {"Overview of the controller", "Safety microcontroller", "Pin Name Description",
                              "Power supply limits",        "Charging sequence",      "Ordering information"};
    for (int p = 0; p < 6; ++p) {
        auto& page = pages[static_cast<std::size_t>(p)];
        page.push_back(make_line(p, openings[p], 62, 11, true));
        page.push_back(make_line(p, "Body text of page " + std::to_string(p + 1), 80, 11));
        page.push_back(make_line(p, "Team Space Log in | Try it free", 46, 9.8f));
    }
    const FurnitureReport report = remove_furniture(pages, heights);
    CHECK_EQ(report.removed_lines, std::size_t{6});
    for (std::size_t p = 0; p < pages.size(); ++p) {
        REQUIRE(pages[p].size() == 2);
        CHECK_EQ(pages[p][0].text, std::string(openings[p]));
    }
}

TEST(furniture_with_the_page_number_stays_furniture_close_to_the_body) {
    // A datasheet: a two-line footer, the first line with the page number,
    // only two lines below the last line of the body.
    std::vector<std::vector<Line>> pages(8);
    const std::vector<float> heights(8, 792.0f);
    for (int p = 0; p < 8; ++p) {
        auto& page = pages[static_cast<std::size_t>(p)];
        page.push_back(make_line(p, "Body text of page " + std::to_string(p + 1), 400, 9));
        page.push_back(make_line(p, "Table continues on the next page...", 716.5f, 9));
        const std::string number = std::to_string(p + 3);
        page.push_back(make_line(p, p % 2 == 0 ? number + " Kinetis KM35 Data Sheet, Rev. 2, March 2020"
                                               : "Kinetis KM35 Data Sheet, Rev. 2, March 2020 " + number,
                                 737.2f, 9));
        page.push_back(make_line(p, "NXP Semiconductors", 751, 9));
    }
    const FurnitureReport report = remove_furniture(pages, heights);
    CHECK_EQ(report.removed_lines, std::size_t{16});
    for (const auto& page : pages) CHECK_EQ(page.size(), std::size_t{2});
}

TEST(furniture_the_head_of_a_table_on_every_page_stays) {
    // A parts list over ten pages: every page starts with the names of the columns. They are no running header.
    const auto kept = [](std::vector<float> head, std::vector<float> row, float first_row) {
        const auto cells = [](int p, float baseline, const std::vector<float>& x, const std::string& word) {
            Line line = make_line(p, word, baseline, 10, false, x[0]);
            for (std::size_t c = 1; c < x.size(); ++c) {
                line.gaps.push_back(static_cast<std::uint32_t>(line.text.size()));
                line.gap_begin.push_back(x[c - 1] + 30);
                line.gap_end.push_back(x[c]);
                line.text += " " + word + std::string(c, 'e');
            }
            line.x1 = x.back() + 30;
            return line;
        };
        std::vector<std::vector<Line>> pages(10);
        for (int p = 0; p < 10; ++p) {
            auto& page = pages[static_cast<std::size_t>(p)];
            page.push_back(cells(p, 50, head, "Name"));
            for (int k = 0; k < 5; ++k) page.push_back(cells(p, first_row + 14.0f * static_cast<float>(k), row, "part" + std::string(static_cast<std::size_t>(p + k), 'x')));
        }
        remove_furniture(pages, std::vector<float>(10, 842.0f));
        return std::ranges::count(pages, std::size_t{6}, &std::vector<Line>::size);
    };
    CHECK_EQ(kept({50, 130, 360}, {50, 130, 360}, 64), std::ptrdiff_t{10});
    CHECK_EQ(kept({50, 130}, {50, 130}, 64), std::ptrdiff_t{10});
    CHECK_EQ(kept({50, 230, 360}, {80, 230, 400}, 64), std::ptrdiff_t{10});   // one column inside the table is enough
    // A header in three parts over a table on one page of ten is a header there too.
    std::vector<std::vector<Line>> pages(10);
    for (int p = 0; p < 10; ++p) {
        auto& page = pages[static_cast<std::size_t>(p)];
        for (const float y : {50.0f, 64.0f}) {
            Line line = make_line(p, y < 60 ? "Pumps Manual 2026" : p == 4 ? "a b c" : std::string(static_cast<std::size_t>(p + 1), 'x') + " goes " + std::string(static_cast<std::size_t>(p + 1), 'y'), y);
            if (y < 60 || p == 4) {
                line.gaps = {static_cast<std::uint32_t>(y < 60 ? 5 : 1), static_cast<std::uint32_t>(y < 60 ? 12 : 3)};
                line.gap_begin = {100, 300};
                line.gap_end = {250, 450};
            }
            page.push_back(line);
        }
    }
    CHECK_EQ(remove_furniture(pages, std::vector<float>(10, 842.0f)).removed_lines, std::size_t{10});
    // The real thing: "ACME | Manual | Rev. 2" over a table with other columns, or set apart from the table.
    CHECK_EQ(kept({50, 230, 360}, {50, 130, 400}, 64), std::ptrdiff_t{0});
    CHECK_EQ(kept({50, 360}, {50, 130, 400}, 64), std::ptrdiff_t{0});
    CHECK_EQ(kept({50, 130, 360}, {50, 130, 360}, 90), std::ptrdiff_t{0});
}

TEST(furniture_the_same_words_on_most_pages_stay_furniture_close_to_the_body) {
    // The header of a book stands right on top of the text; the pages that start a chapter have none (2 of 10).
    const auto removed = [](int with_header, int page_count, float header = 40) {
        std::vector<std::vector<Line>> pages(static_cast<std::size_t>(page_count));
        for (int p = 0; p < page_count; ++p) {
            auto& page = pages[static_cast<std::size_t>(p)];
            if (p % 10 < with_header) page.push_back(make_line(p, "A reference guide, 2nd edition", header));
            const std::string word(static_cast<std::size_t>(p + 1), 'x');
            page.push_back(make_line(p, word + " goes on " + word, 56));
            page.push_back(make_line(p, word + " ends " + word, 300));
        }
        return remove_furniture(pages, std::vector<float>(static_cast<std::size_t>(page_count), 842.0f)).removed_lines;
    };
    CHECK_EQ(removed(8, 20), std::size_t{16});
    // Not certain: on half of the pages, or in a short document.
    CHECK_EQ(removed(5, 20), std::size_t{0});
    CHECK_EQ(removed(7, 7), std::size_t{7});
    CHECK_EQ(removed(8, 9), std::size_t{0});
    // A little further from the text, ten pages are enough.
    CHECK_EQ(removed(5, 20, 34), std::size_t{10});
    CHECK_EQ(removed(4, 16, 34), std::size_t{0});
}

TEST(furniture_stands_further_in_where_the_margins_are_wide) {
    // The standard LaTeX classes print the page number 90 points above the lower edge of A4 and the running header 101
    // points below the upper one.
    const auto left = [](auto&& top, auto&& bottom, float bottom_y = 752, float size = 10) {
        std::vector<std::vector<Line>> pages(8);
        for (int p = 0; p < 8; ++p) {
            auto& page = pages[static_cast<std::size_t>(p)];
            const std::string head = top(p), foot = bottom(p);
            if (!head.empty()) page.push_back(make_line(p, head, 101, size));
            for (int k = 0; k < 4; ++k) page.push_back(make_line(p, "Pump " + std::string(static_cast<std::size_t>(5 * k + p + 1), 'x'), 130 + 150.0f * static_cast<float>(k)));
            if (!foot.empty()) page.push_back(make_line(p, foot, bottom_y, 10, false, 295));
        }
        std::size_t lines = 0;
        remove_furniture(pages, std::vector<float>(8, 842.0f));
        for (const auto& page : pages) lines += page.size();
        return lines - 32;
    };
    const auto none = [](int) { return std::string(); };
    const char* roman[] = {"i", "ii", "1", "2", "3", "4", "5", "6"};
    const char* any[] = {"7", "3", "9", "1", "8", "2", "6", "4"};
    const auto numbers = [&](int p) { return std::string(roman[p]); };
    CHECK_EQ(left(none, numbers), std::size_t{0});
    CHECK_EQ(left([](int p) { return p < 2 ? "" : std::to_string(p - 1) + " CHAPTER " + std::to_string(p / 4 + 1) + ". PUMPS"; }, numbers), std::size_t{0});
    CHECK_EQ(left([](int p) { return p < 3 ? "" : "Pump manual 1.4"; }, none), std::size_t{0});
    CHECK_EQ(left([](int p) { return p % 2 ? "Pump manual 1.4" : "Valves and pipes"; }, none), std::size_t{0});
    // Numbers that do not grow with the pages are text: the last row of a table. So are words that change, words on
    // few pages, other numbers, one question on each page, a large or a bold title.
    CHECK_EQ(left(none, [&](int p) { return std::string(any[p]); }), std::size_t{8});
    CHECK_EQ(left([&](int p) { return "Order number " + std::to_string(4711 + p * p); }, none), std::size_t{8});
    CHECK_EQ(left([](int p) { return p < 4 ? "" : "Pump manual 1.4"; }, none), std::size_t{4});
    CHECK_EQ(left([](int p) { return "Question " + std::to_string(p + 1); }, none), std::size_t{8});
    CHECK_EQ(left([](int p) { return "Page " + std::to_string(p + 1); }, none), std::size_t{0});
    CHECK_EQ(left([](int p) { return "Data sheet of pump " + std::to_string(p + 1); }, none, 752, 14), std::size_t{8});
    CHECK_EQ(left([](int p) { return "pumps.example.com " + std::to_string(p + 1); }, none), std::size_t{0});
    CHECK_EQ(left(none, [](int p) { return "— " + std::to_string(p + 1) + " —"; }), std::size_t{0});
    CHECK_EQ(left(none, [](int p) { return "Page " + std::to_string(p + 1) + "/8"; }), std::size_t{0});
    CHECK_EQ(left(none, [](int p) { return "pumps.example.com 1.4 " + std::to_string(p + 1) + " of 8"; }), std::size_t{0});
    CHECK_EQ(left([](int p) { return "Page " + std::to_string(p + 1) + " Pumps and valves"; }, none), std::size_t{0});
    // Too far in for words; a number alone can stand anywhere below the text.
    CHECK_EQ(left(none, [](int) { return std::string("Pump manual 1.4"); }, 680), std::size_t{8});
    CHECK_EQ(left(none, numbers, 650), std::size_t{0});
}

TEST(furniture_with_a_fixed_and_a_changing_part) {
    // The title of the book at the left, that of the chapter at the right.
    const auto removed = [](int pages_of_a_chapter, bool title_first) {
        std::vector<std::vector<Line>> pages(12);
        for (int p = 0; p < 12; ++p) {
            auto& page = pages[static_cast<std::size_t>(p)];
            const std::string title = "Pump Manual", chapter = "Chapter " + std::string(static_cast<std::size_t>(p / pages_of_a_chapter + 1), 'I');
            Line head = make_line(p, title_first ? title : chapter, 101);
            head.gaps = {static_cast<std::uint32_t>(head.text.size())};
            head.gap_begin = {150};
            head.gap_end = {400};
            head.text += " " + (title_first ? chapter : title);
            page.push_back(head);
            for (int k = 0; k < 4; ++k) page.push_back(make_line(p, std::string(static_cast<std::size_t>(5 * k + p + 1), 'x') + " pumps", 140 + 150.0f * static_cast<float>(k)));
        }
        return remove_furniture(pages, std::vector<float>(12, 842.0f)).removed_lines;
    };
    CHECK_EQ(removed(4, true), std::size_t{12});
    CHECK_EQ(removed(4, false), std::size_t{12});
    CHECK_EQ(removed(1, true), std::size_t{0});   // a form: "Order number | 4711" tells something new on each page

    // A reference with one command on each page: "Class | A" at its foot, with values that come again.
    for (const bool side_by_side : {false, true}) {
        std::vector<std::vector<Line>> pages(20);
        for (int p = 0; p < 20; ++p) {
            auto& page = pages[static_cast<std::size_t>(p)];
            for (int k = 0; k < 4; ++k) page.push_back(make_line(p, std::string(static_cast<std::size_t>(5 * k + p + 1), 'x') + " pumps", 140 + 150.0f * static_cast<float>(k)));
            const std::string value = p % 3 == 0 ? "Basic" : "Extended";
            page.push_back(make_line(p, side_by_side ? "Pump class" : "Pump class " + value, 740));
            if (side_by_side) page.push_back(make_line(p, value, 740, 10, false, 300));
            else {
                page.back().gaps = {10};
                page.back().gap_begin = {130};
                page.back().gap_end = {300};
            }
        }
        CHECK_EQ(remove_furniture(pages, std::vector<float>(20, 842.0f)).removed_lines, std::size_t{0});
    }

    // The same with the value below its label, inside the band, and a footer below both.
    std::vector<std::vector<Line>> pages(20);
    for (int p = 0; p < 20; ++p) {
        auto& page = pages[static_cast<std::size_t>(p)];
        for (int k = 0; k < 4; ++k) page.push_back(make_line(p, std::string(static_cast<std::size_t>(5 * k + p + 1), 'x') + " pumps", 140 + 150.0f * static_cast<float>(k)));
        page.push_back(make_line(p, "Pump class", 760));
        page.push_back(make_line(p, p % 3 == 0 ? "Basic pumps" : "Extended pumps", 775));
        page.push_back(make_line(p, "Pump Manual " + std::to_string(p + 1), 810));
    }
    CHECK_EQ(remove_furniture(pages, std::vector<float>(20, 842.0f)).removed_lines, std::size_t{20});
    // Text outside of the page is no reason to stop.
    pages[3] = {make_line(3, "far below", 5000), make_line(3, "and further", 5020)};
    remove_furniture(pages, std::vector<float>(20, 842.0f));
}

TEST(furniture_further_in_is_the_outermost_text_and_set_apart_from_the_body) {
    const auto document = [](bool note, float first_line) {
        std::vector<std::vector<Line>> pages(8);
        const char* notes[] = {"See the plan", "Ask the maker", "Keep it dry", "Do not open", "Oil is hot", "Use gloves", "No smoking", "Call for help"};
        for (int p = 0; p < 8; ++p) {
            auto& page = pages[static_cast<std::size_t>(p)];
            if (note) page.push_back(make_line(p, notes[p], 30));
            page.push_back(make_line(p, "Planning Commission", 80));
            page.push_back(make_line(p, "Minutes - 06/08/2011", 94));
            page.push_back(make_line(p, "Page " + std::to_string(p + 1), 108));
            page.push_back(make_line(p, "The text " + std::string(static_cast<std::size_t>(p + 1), 'x'), first_line));
            page.push_back(make_line(p, "goes on " + std::string(static_cast<std::size_t>(p + 1), 'y'), 400));
        }
        return remove_furniture(pages, std::vector<float>(8, 842.0f)).removed_lines;
    };
    CHECK_EQ(document(false, 140), std::size_t{24});   // a header of three lines
    CHECK_EQ(document(true, 140), std::size_t{0});     // text further out
    CHECK_EQ(document(false, 114), std::size_t{8});    // the words may belong to the text: only the page number is certain
    // The same words, but every time at another height; and a header right on top of the text, on every one of many pages.
    const auto header = [](int page_count, auto&& height, float first_line) {
        std::vector<std::vector<Line>> pages(static_cast<std::size_t>(page_count));
        for (int p = 0; p < page_count; ++p) {
            const std::string word(static_cast<std::size_t>(p + 1), 'x');
            pages[static_cast<std::size_t>(p)] = {make_line(p, "Keep the pump dry", height(p)), make_line(p, word + " text " + word, first_line), make_line(p, word + " end " + word, 400)};
        }
        return remove_furniture(pages, std::vector<float>(static_cast<std::size_t>(page_count), 842.0f)).removed_lines;
    };
    CHECK_EQ(header(12, [](int) { return 90.0f; }, 140), std::size_t{12});
    CHECK_EQ(header(12, [](int p) { return 85.0f + 4.0f * static_cast<float>(p); }, 200), std::size_t{0});
    CHECK_EQ(header(12, [](int) { return 90.0f; }, 106), std::size_t{12});
    CHECK_EQ(header(8, [](int) { return 90.0f; }, 106), std::size_t{0});
    // The only text of its page is no furniture.
    std::vector<std::vector<Line>> pages(8);
    for (int p = 0; p < 8; ++p) pages[static_cast<std::size_t>(p)].push_back(make_line(p, "This page is blank " + std::to_string(p + 1), 120));
    CHECK_EQ(remove_furniture(pages, std::vector<float>(8, 842.0f)).removed_lines, std::size_t{0});
}

TEST(furniture_further_in_that_is_missing_on_some_pages) {
    // Every third page starts a part, without the header; its number is printed smaller there: a "c" is a letter.
    std::vector<std::vector<Line>> pages(18);
    for (int p = 0; p < 18; ++p) {
        auto& page = pages[static_cast<std::size_t>(p)];
        const std::string word(static_cast<std::size_t>(p + 1), 'x');
        page.push_back(p % 3 == 2 ? make_line(p, "Notes", 140, 14) : make_line(p, "Pump Manual", 101));
        page.push_back(make_line(p, word + " text " + word, 170));
        page.push_back(make_line(p, word + " end " + word, 400));
        page.push_back(p == 5 ? make_line(p, "c", 700, 7) : make_line(p, std::to_string(p + 1), 752));
    }
    CHECK_EQ(remove_furniture(pages, std::vector<float>(18, 842.0f)).removed_lines, std::size_t{29});
    CHECK_EQ(pages[5].back().text, std::string("c"));
}

TEST(furniture_known_from_other_pages_is_furniture_on_a_turned_page) {
    // Pages 7 to 10 lie on their side: the footer stands at another distance from the edge there.
    const auto removed = [](const char* turned, float size, bool bold = false, std::uint16_t font = 0) {
        std::vector<std::vector<Line>> pages(14);
        std::vector<float> heights(14, 842.0f);
        for (int p = 0; p < 14; ++p) {
            const bool side = p > 5 && p < 10;
            auto& page = pages[static_cast<std::size_t>(p)];
            if (side) heights[static_cast<std::size_t>(p)] = 595;
            page.push_back(make_line(p, "The text " + std::string(static_cast<std::size_t>(p + 1), 'x'), 300));
            page.push_back(make_line(p, (side ? turned : "Report 21 | Page ") + std::to_string(p + 1) + " of 14", side ? 560 : 815, side ? size : 8, side && bold));
            if (side) page.back().font = font;
        }
        return remove_furniture(pages, heights).removed_lines;
    };
    CHECK_EQ(removed("Report 21 | Page ", 8), std::size_t{14});
    CHECK_EQ(removed("Report 21 | Page ", 12), std::size_t{10});
    CHECK_EQ(removed("See the plan on ", 8), std::size_t{10});
    CHECK_EQ(removed("Report 21 | Page ", 8, true), std::size_t{10});
    CHECK_EQ(removed("Report 21 | Page ", 8, false, 3), std::size_t{10});
}

TEST(furniture_of_the_right_pages_only_is_measured_against_the_right_pages) {
    // A journal sets the header of the right pages at another height than the one of the left pages.
    const auto removed = [](std::size_t page_count, auto&& has_header) {
        std::vector<std::vector<Line>> pages(page_count);
        for (std::size_t p = 0; p < page_count; ++p) {
            const int n = static_cast<int>(p);
            if (has_header(p)) pages[p].push_back(make_line(n, "ZHOU et al. " + std::to_string(859 + p), 29, 7));
            pages[p].push_back(make_line(n, "Body text of page " + std::to_string(p + 1), 80));
        }
        return remove_furniture(pages, std::vector<float>(page_count, 782.0f)).removed_lines;
    };
    // The first page has none, nor has the wide table on page 9: 5 of 13 pages, but 5 of the 7 right pages.
    CHECK_EQ(removed(13, [](std::size_t p) { return p % 2 == 0 && p != 0 && p != 8; }), std::size_t{5});
    // Not certain enough: 4 of 9 right pages; three pages only; left and right pages.
    CHECK_EQ(removed(17, [](std::size_t p) { return p % 2 == 0 && p < 8; }), std::size_t{0});
    CHECK_EQ(removed(8, [](std::size_t p) { return p % 2 == 0 && p != 0; }), std::size_t{0});
    CHECK_EQ(removed(13, [](std::size_t p) { return p >= 2 && p < 7; }), std::size_t{0});
}

// ---- columns of tables set tight -----------------------------------------------

namespace {

// A line of words placed at given x positions: each word 5.5 points per
// character wide, spaces between them where the next word starts. A gap of
// two font sizes or more is a sure column gap, as the line builder makes it.
Line placed_line(float baseline, std::initializer_list<std::pair<float, const char*>> words, float size = 10) {
    Line line;
    line.baseline = baseline;
    line.size = size;
    line.y0 = baseline - 7;
    line.y1 = baseline + 2;
    float right = 0;
    for (const auto& [x, w] : words) {
        if (line.text.empty()) {
            line.x0 = line.origin_x = x;
        } else {
            if (x - right > 2 * size) {
                line.gaps.push_back(static_cast<std::uint32_t>(line.text.size()));
                line.gap_begin.push_back(right);
                line.gap_end.push_back(x);
            }
            line.text += ' ';
            line.space_begin.push_back(right);
            line.space_end.push_back(x);
            line.space_spans.push_back(x - right);
        }
        line.text += w;
        right = x + 5.5f * static_cast<float>(std::string_view(w).size());
    }
    line.x1 = right;
    return line;
}

}  // namespace

TEST(columns_of_a_tight_table_are_found_from_its_rows) {
    // Like LaTeX: "Supply voltage" and "-0.5" only 12 points apart, the header
    // row has no sure gap at all, its "Parameter" wider than the cells below.
    std::vector<Line> lines;
    lines.push_back(placed_line(100, {{72, "Stresses"}, {119, "above"}, {152, "these"}, {185, "values"}, {222, "may"}, {243, "damage."}}));
    lines.push_back(placed_line(116, {{72, "Symbol"}, {120, "Parameter"}, {245, "Min"}, {275, "Max"}, {305, "Unit"}}));
    lines.push_back(placed_line(130, {{72, "VIN"}, {120, "Supply"}, {157, "voltage"}, {245, "-0.5"}, {275, "32"}, {305, "V"}}));
    lines.push_back(placed_line(144, {{72, "VIO"}, {120, "Voltage"}, {162, "on"}, {177, "any"}, {197, "input"}, {245, "-0.5"}, {275, "30"}, {305, "V"}}));
    lines.push_back(placed_line(158, {{72, "TSTG"}, {120, "Storage"}, {162, "temperature"}, {245, "-40"}, {275, "85"}, {305, "C"}}));
    const std::size_t added = mark_table_columns(lines, {});
    CHECK(added > 0);
    CHECK(!lines[0].table);                         // the sentence above stays text
    CHECK(lines[0].gaps.empty());
    CHECK(lines[1].table);                          // the header row joins the table
    CHECK_EQ(row_text(lines[1]), std::string("Symbol | Parameter | Min | Max | Unit"));
    CHECK_EQ(row_text(lines[2]), std::string("VIN | Supply voltage | -0.5 | 32 | V"));
    CHECK_EQ(row_text(lines[4]), std::string("TSTG | Storage temperature | -40 | 85 | C"));

    // Two columns are a table too, but a numbered list is not.
    std::vector<Line> two;
    two.push_back(placed_line(100, {{72, "Supply"}, {109, "voltage"}, {200, "12"}, {216, "to"}, {230, "30"}, {246, "V"}}));
    two.push_back(placed_line(114, {{72, "Weight"}, {200, "160"}, {222, "g"}}));
    two.push_back(placed_line(128, {{72, "Protection"}, {130, "class"}, {200, "IP20"}}));
    mark_table_columns(two, {});
    CHECK(two[0].table && two[1].table && two[2].table);
    CHECK_EQ(row_text(two[1]), std::string("Weight | 160 g"));
    std::vector<Line> list;
    list.push_back(placed_line(100, {{72, "1."}, {100, "Hook"}, {127, "the"}, {148, "edge."}}));
    list.push_back(placed_line(114, {{72, "2."}, {100, "Press"}, {133, "the"}, {154, "latch."}}));
    list.push_back(placed_line(128, {{72, "3."}, {100, "Check"}, {133, "it."}}));
    mark_table_columns(list, {});
    CHECK(!list[0].table && !list[1].table && !list[2].table);
}

TEST(a_wide_space_in_a_row_is_a_column_gap_also_where_another_row_crosses_it) {
    // 13.5 points between "0.5" and "32": no sure gap, and "not measured" stands across the place. In the line of
    // text above the table the same space means nothing.
    std::vector<Line> lines = {placed_line(80, {{72, "All"}, {102, "values"}, {140.5f, "with"}, {168, "their"}, {201, "limits."}}),
                               placed_line(116, {{72, "VIN"}, {150, "0.5"}, {180, "32"}, {300, "V"}}),
                               placed_line(130, {{72, "VIO"}, {150, "not"}, {172, "measured"}, {300, "V"}}),
                               placed_line(144, {{72, "TSTG"}, {150, "-40"}, {180, "85"}, {300, "C"}})};
    mark_table_columns(lines, {});
    CHECK_EQ(row_text(lines[1]), std::string("VIN | 0.5 | 32 | V"));
    CHECK_EQ(row_text(lines[2]), std::string("VIO | not measured | V"));
    CHECK_EQ(row_text(lines[3]), std::string("TSTG | -40 | 85 | C"));
    CHECK(lines[0].gaps.empty());
}


// ---- the table engine: the text of a cell, and tables drawn with lines ------------

TEST(table_cell_lines_join_without_a_space_only_where_a_name_is_broken_inside_itself) {
    // A code in capitals that breaks at its own hyphen; a minus sign after a word is not a break.
    CHECK(continues_word("US-GAAP", "-1010", false));
    CHECK(!continues_word("Voltage range", "-0.3 to 3", false));
    CHECK(!continues_word("range", "-0.3", false));
    // An amount broken inside itself: the cents are completed, or a group of three digits follows.
    CHECK(continues_word("($1,433,600.", "00)", false));
    CHECK(continues_word("($788,400.0", "0)", false));
    CHECK(continues_word("$1,433,", "600.00", false));
    CHECK(!continues_word("$1,433,600.00", "00)", false));
    CHECK(!continues_word("See step 5.", "10 items", false));
    // Names with "_" in capitals: two halves of one name, but not two names of one kind.
    CHECK(continues_word("CAN_FD_CONT", "ROL_STATUS", false));
    CHECK(continues_word("CAN_FD_TIM", "ING_A", false));
    CHECK(!continues_word("SPI_CLK", "SPI_MISO", false));
    // Numbers one under the other are not a name: "10" over "11" is not "1011".
    CHECK(!continues_word("0", "0", false));
    CHECK(!continues_word("10", "11", false));
    CHECK(continues_word("LCD_P2", "4", false));        // as before
    CHECK(continues_word("US-GAAP-101", "0", false));
    std::string cell = "CAN_FD_CONT";
    join_cell_line(cell, "ROL_STATUS", false);
    CHECK_EQ(cell, std::string("CAN_FD_CONTROL_STATUS"));
    join_cell_line(cell, "sticky bits", false);
    CHECK_EQ(cell, std::string("CAN_FD_CONTROL_STATUS sticky bits"));
}

namespace {

// A page of lines placed in the cells of a grid: the rules of the grid (a rectangle per cell, as
// a table of a word processor draws them) and the words.
Rule h_rule(float y, float x0, float x1) { return Rule{x0, y, x1, y, 0.5f}; }
Rule v_rule(float x, float y0, float y1) { return Rule{x, y0, x, y1, 0.5f}; }

std::vector<Rule> grid_rules(std::vector<float> xs, std::vector<float> ys) {
    std::vector<Rule> rules;
    for (const float y : ys) rules.push_back(h_rule(y, xs.front(), xs.back()));
    for (const float x : xs) rules.push_back(v_rule(x, ys.front(), ys.back()));
    return rules;
}

Line text_in(float x, float baseline, const char* text) {
    return placed_line(baseline, {{x, text}});
}

}  // namespace

TEST(lattice_reads_a_ruled_table_and_its_merged_cells) {
    // Three columns (x 50, 150, 250, 350), three rows (y 100, 120, 140, 160). The title spans the
    // three columns; the cell "North" spans the two rows under it.
    std::vector<Rule> rules = {h_rule(100, 50, 350), h_rule(160, 50, 350), v_rule(50, 100, 160), v_rule(350, 100, 160),
                               h_rule(120, 50, 350), v_rule(150, 120, 160), v_rule(250, 120, 160), h_rule(140, 150, 350)};
    std::vector<Line> lines;
    lines.push_back(text_in(60, 114, "Sales"));
    lines.push_back(placed_line(134, {{60, "North"}, {160, "Urban"}, {260, "10"}}));
    lines.push_back(placed_line(154, {{160, "Rural"}, {260, "7"}}));
    std::int32_t id = kLatticeTableId;
    const LatticeReport report = find_lattice_tables(lines, rules, id);
    CHECK_EQ(report.tables, std::size_t{1});
    CHECK_EQ(report.spans, std::size_t{2});
    CHECK_EQ(lines.size(), std::size_t{3});
    CHECK(lines[0].cells == (std::vector<std::string>{"Sales [>>]", "", ""}));
    CHECK(lines[1].cells == (std::vector<std::string>{"North [=]", "Urban", "10"}));
    CHECK(lines[2].cells == (std::vector<std::string>{"", "Rural", "7"}));
    CHECK(lines[0].tag_table == lines[2].tag_table && lines[0].tag_table >= kLatticeTableId);
    CHECK(lines[1].table);
}

TEST(lattice_joins_a_cell_of_several_lines_and_a_name_broken_in_it) {
    const std::vector<Rule> rules = grid_rules({50, 130, 230}, {100, 120, 160});
    std::vector<Line> lines;
    lines.push_back(placed_line(114, {{56, "Name"}, {136, "Meaning"}}));
    lines.push_back(placed_line(134, {{56, "CAN_FD_CONT"}, {136, "Controls"}, {180, "the"}}));
    lines.push_back(placed_line(148, {{56, "ROL_STATUS"}, {136, "status"}, {170, "flags"}}));
    std::int32_t id = kLatticeTableId;
    CHECK_EQ(find_lattice_tables(lines, rules, id).tables, std::size_t{1});
    CHECK_EQ(lines.size(), std::size_t{2});
    CHECK(lines[1].cells == (std::vector<std::string>{"CAN_FD_CONTROL_STATUS", "Controls the status flags"}));
}

TEST(lattice_splits_values_stacked_in_a_cell_into_rows_but_not_a_cell_that_wraps) {
    const std::vector<Rule> rules = grid_rules({50, 150, 200, 250}, {100, 120, 190});
    std::vector<Line> lines;
    lines.push_back(placed_line(114, {{56, "Threshold"}, {156, "Min"}, {206, "Max"}}));
    for (int i = 0; i < 3; ++i) {
        const float y = 134 + 14.0f * static_cast<float>(i);
        const std::string number = std::to_string(i + 1);
        const std::string lo = "2." + std::to_string(i) + "0", hi = "2." + std::to_string(i) + "9";
        lines.push_back(placed_line(y, {{56, "Level"}, {92, number.c_str()}, {156, lo.c_str()}, {206, hi.c_str()}}));
    }
    std::int32_t id = kLatticeTableId;
    CHECK_EQ(find_lattice_tables(lines, rules, id).tables, std::size_t{1});
    CHECK_EQ(lines.size(), std::size_t{4});           // the header and one row per level
    CHECK(lines[2].cells == (std::vector<std::string>{"Level 2", "2.10", "2.19"}));

    // Wrapped text: the lines of one cell are one cell.
    std::vector<Line> wrapped;
    wrapped.push_back(placed_line(114, {{56, "Name"}, {156, "Note"}, {206, "Max"}}));
    wrapped.push_back(placed_line(134, {{56, "Reset"}, {156, "Holds"}, {186, "it"}, {206, "5"}}));
    wrapped.push_back(placed_line(148, {{156, "reg"}}));
    std::int32_t id2 = kLatticeTableId;
    CHECK_EQ(find_lattice_tables(wrapped, rules, id2).tables, std::size_t{1});
    CHECK(wrapped[1].cells == (std::vector<std::string>{"Reset", "Holds it reg", "5"}));
}

TEST(lattice_leaves_a_grid_that_is_not_a_table_to_the_other_methods) {
    // A chart: grid lines with numbers outside and no text in the boxes.
    std::vector<Rule> rules = grid_rules({100, 140, 180, 220, 260}, {100, 130, 160, 190, 220});
    std::vector<Line> chart;
    chart.push_back(placed_line(100, {{70, "40"}}));
    chart.push_back(placed_line(130, {{70, "30"}}));
    chart.push_back(placed_line(160, {{70, "20"}}));
    chart.push_back(placed_line(240, {{98, "Jan"}, {138, "Feb"}, {178, "Mar"}}));
    std::int32_t id = kLatticeTableId;
    const LatticeReport report = find_lattice_tables(chart, rules, id);
    CHECK_EQ(report.tables, std::size_t{0});
    CHECK_EQ(chart.size(), std::size_t{4});
    CHECK(chart[0].cells.empty());

    // A frame round a paragraph is one cell: not a table.
    std::vector<Line> frame;
    frame.push_back(placed_line(120, {{60, "Note:"}, {100, "do"}, {120, "not"}, {150, "open"}}));
    frame.push_back(placed_line(134, {{60, "the"}, {80, "cover."}}));
    std::vector<Rule> box = {h_rule(100, 50, 300), h_rule(150, 50, 300), v_rule(50, 100, 150), v_rule(300, 100, 150)};
    std::int32_t id2 = kLatticeTableId;
    CHECK_EQ(find_lattice_tables(frame, box, id2).tables, std::size_t{0});

    // Rows drawn in blocks: two cells hold four lines each, the rules between the rows are not
    // drawn - the lines are read by the text.
    const std::vector<Rule> blocks = grid_rules({50, 150, 250}, {100, 120, 190});
    std::vector<Line> block;
    block.push_back(placed_line(114, {{56, "Code"}, {156, "Meaning"}}));
    const char* names[] = {"Reserved", "Software", "Timer", "External"};
    for (int i = 0; i < 4; ++i) {
        const std::string code = "c" + std::to_string(i);
        block.push_back(placed_line(134 + 12.0f * static_cast<float>(i), {{56, code.c_str()}, {156, names[i]}}));
    }
    std::int32_t id3 = kLatticeTableId;
    CHECK_EQ(find_lattice_tables(block, blocks, id3).tables, std::size_t{0});
}

TEST(lattice_does_not_read_a_page_drawn_with_thousands_of_lines) {
    std::vector<Rule> rules;
    for (int i = 0; i < 1000; ++i) {
        rules.push_back(h_rule(100 + 2.5f * static_cast<float>(i), 50, 350));
        rules.push_back(v_rule(50 + 3.0f * static_cast<float>(i), 100, 2600));
    }
    std::vector<Line> lines;
    lines.push_back(placed_line(114, {{56, "Name"}, {156, "Value"}}));
    lines.push_back(placed_line(134, {{56, "Reset"}, {156, "5"}}));
    std::int32_t id = kLatticeTableId;
    const LatticeReport report = find_lattice_tables(lines, rules, id);
    CHECK_EQ(report.tables, std::size_t{0});
    CHECK_EQ(report.left, std::size_t{0});   // not even tried: the page is a drawing
    CHECK(lines[0].cells.empty());
}

TEST(lattice_leaves_a_table_alone_when_a_word_crosses_a_line_of_the_grid) {
    const std::vector<Rule> rules = grid_rules({50, 100, 150}, {100, 120, 140});
    std::vector<Line> lines;
    lines.push_back(placed_line(114, {{56, "Name"}, {106, "Value"}}));
    lines.push_back(placed_line(134, {{56, "overflowing"}, {120, "5"}}));   // "overflowing" runs over the line at x = 100
    std::int32_t id = kLatticeTableId;
    CHECK_EQ(find_lattice_tables(lines, rules, id).tables, std::size_t{0});
}

namespace {

// The lines after the stored order was read: a row as its cells with " | " between them, a line left as it was as its text.
std::vector<std::string> stored_order(std::vector<Line> lines) {
    std::int32_t id = kLatticeTableId;
    find_stored_tables(lines, id);
    std::vector<std::string> out;
    for (const Line& l : lines) {
        std::string row = l.cells.empty() ? l.text : l.cells[0];
        for (std::size_t c = 1; c < l.cells.size(); ++c) row += " | " + l.cells[c];
        out.push_back(row);
    }
    return out;
}

std::size_t stored_tables(std::vector<Line> lines) {
    std::int32_t id = kLatticeTableId;
    return find_stored_tables(lines, id);
}

using Rows = std::vector<std::string>;

// A table of three rows whose lines all stand 12 points apart; only the order they are stored in tells that
// "of 2019" goes on with "First trial" and "in winter" with "fewer falls".
std::vector<Line> trials() {
    return {placed_line(100, {{72, "Study"}, {200, "Country"}, {330, "Result"}}),
            placed_line(112, {{72, "First"}, {105, "trial"}}),
            placed_line(124, {{72, "of"}, {88, "2019"}}),
            placed_line(112, {{200, "Norway"}, {330, "fewer"}, {363, "falls"}}),
            placed_line(124, {{330, "in"}, {346, "winter"}}),
            placed_line(136, {{72, "Second"}, {200, "Spain"}, {330, "no"}, {346, "change"}}),
            placed_line(148, {{330, "at"}, {346, "all"}}),
            placed_line(160, {{72, "Third"}, {200, "Chile"}, {330, "more"}, {357, "falls"}})};
}
const Rows kTrials = {"Study | Country | Result", "First trial of 2019 | Norway | fewer falls in winter",
                      "Second | Spain | no change at all", "Third | Chile | more falls"};

Rows with(Rows rows, const Rows& more) {
    rows.insert(rows.end(), more.begin(), more.end());
    return rows;
}

}  // namespace

TEST(stored_order_tells_a_cell_that_wraps_from_the_next_row) {
    CHECK(stored_order(trials()) == kTrials);
    std::vector<Line> lines = trials();
    std::int32_t id = kLatticeTableId;
    CHECK_EQ(find_stored_tables(lines, id), std::size_t{1});
    CHECK_EQ(id, kLatticeTableId + 1);
    CHECK(lines[0].table && lines[0].tag_table == kLatticeTableId && lines[3].tag_table == kLatticeTableId);
    CHECK_EQ(lines[1].baseline, 112.0f);

    // Stored line by line the same lines say nothing about their rows: they stay as they are.
    lines = trials();
    std::ranges::stable_sort(lines, {}, &Line::baseline);
    CHECK_EQ(stored_tables(lines), std::size_t{0});
}

TEST(stored_order_reads_cells_set_in_the_middle_of_their_row_and_empty_cells) {
    std::vector<Line> lines = {placed_line(100, {{72, "Country"}, {200, "Group"}, {330, "Falls"}}),
                               text_in(72, 118, "Norway"),
                               text_in(200, 112, "Women"),
                               placed_line(124, {{200, "and"}, {222, "girls"}}),
                               text_in(330, 118, "12"),
                               placed_line(136, {{200, "Men"}, {330, "7"}}),
                               placed_line(148, {{72, "Spain"}, {200, "Women"}, {330, "9"}}),
                               placed_line(160, {{200, "Men"}, {330, "4"}})};
    CHECK(stored_order(lines) == (Rows{"Country | Group | Falls", "Norway | Women and girls | 12", " | Men | 7", "Spain | Women | 9", " | Men | 4"}));
}

TEST(stored_order_needs_evidence_that_the_cells_are_stored_one_after_the_other) {
    // "yes" and "no" stand in the middle beside a last cell of two lines: only that tells it. The rows are far
    // apart. The running header of the page, two cells far above, is no row.
    const auto table = [](float up) {
        std::vector<Line> lines = {placed_line(20, {{72, "Page"}, {330, "7"}}),
                                   placed_line(100, {{72, "Name"}, {200, "Used"}, {330, "Remark"}})};
        for (float y = 130; y < 300; y += 70) {
            lines.push_back(placed_line(y, {{72, "Valve"}, {200, "yes"}}));
            lines.push_back(placed_line(y - up, {{330, "open"}, {357.5f, "all"}}));
            lines.push_back(placed_line(y - up + 12, {{330, "the"}, {352, "time"}}));
        }
        return lines;
    };
    CHECK(stored_order(table(6)) == (Rows{"Page 7", "Name | Used | Remark", "Valve | yes | open all the time", "Valve | yes | open all the time", "Valve | yes | open all the time"}));
    CHECK_EQ(stored_tables(table(12)), std::size_t{0});   // lines that only stand higher prove nothing

    // Labels of two lines with the values beside the second one: this is also the order from top to bottom.
    std::vector<Line> lines;
    for (float y = 100; y < 200; y += 30) {
        lines.push_back(text_in(72, y, "Valve"));
        lines.push_back(placed_line(y + 12, {{72, "open"}, {200, "yes"}, {330, "all"}}));
    }
    CHECK_EQ(stored_tables(lines), std::size_t{0});
}

TEST(stored_order_a_title_over_a_row_is_a_row_of_its_own) {
    // "Gender" stands over the first cell of the row "Men". "Smoking / now" is one cell: its numbers stand in
    // the middle beside it.
    std::vector<Line> lines = {placed_line(100, {{72, "Label"}, {200, "Cases"}, {330, "Controls"}}),
                               text_in(72, 112, "Gender"),
                               text_in(78, 124, "Men"),
                               placed_line(124, {{200, "52.3"}, {330, "51.9"}}),
                               placed_line(136, {{78, "Women"}, {200, "47.7"}, {330, "48.1"}}),
                               text_in(72, 148, "Smoking"),
                               text_in(72, 160, "now"),
                               placed_line(154, {{200, "20.1"}, {330, "19.8"}})};
    CHECK(stored_order(lines) == (Rows{"Label | Cases | Controls", "Gender |  | ", "Men | 52.3 | 51.9", "Women | 47.7 | 48.1", "Smoking now | 20.1 | 19.8"}));

    // Titles that run across the columns, over every row: rows like the others.
    lines = {placed_line(100, {{72, "Label"}, {200, "Cases"}, {330, "Controls"}})};
    const Line wide = placed_line(0, {{72, "At"}, {88.5f, "the"}, {110.5f, "time"}, {138, "of"}, {154.5f, "the"}, {176.5f, "second"}, {215, "visit"}});
    Rows rows = {"Label | Cases | Controls"};
    for (float y = 120; y < 250; y += 40) {
        lines.push_back(wide);
        lines.back().baseline = y;
        lines.push_back(text_in(72, y + 20, "Falls"));
        lines.push_back(text_in(72, y + 29, "indoors"));
        lines.push_back(placed_line(y + 20, {{200, "5.2"}, {330, "5.1"}}));
        rows.push_back(wide.text + " |  | ");
        rows.push_back("Falls indoors | 5.2 | 5.1");
    }
    CHECK(stored_order(lines) == rows);
}

TEST(stored_order_a_block_stored_column_by_column_is_a_row_for_each_line) {
    std::vector<Line> lines = {placed_line(100, {{72, "Number"}, {200, "Access"}, {330, "Name"}})};
    const auto block = [&](float y, std::initializer_list<std::initializer_list<const char*>> columns) {
        float x = 72;
        for (const auto& column : columns) {
            float at = y;
            for (const char* text : column) {
                lines.push_back(text_in(x, at, text));
                at += 12;
            }
            x += x < 200 ? 128 : 130;
        }
    };
    block(112, {{"0x100", "0x104", "0x105"}, {"SRW", "SRW", "SRO"}, {"sstatus", "sie", "stvec"}});
    block(148, {{"0x140", "0x141"}, {"SRW", "SRO"}, {"sscratch", "sepc"}});
    const Rows rows = {"Number | Access | Name", "0x100 | SRW | sstatus", "0x104 | SRW | sie", "0x105 | SRO | stvec", "0x140 | SRW | sscratch", "0x141 | SRO | sepc"};
    CHECK(stored_order(lines) == rows);

    // Two lines in every cell are no block of rows as long as no block of three says so.
    lines = trials();
    lines.push_back(placed_line(172, {{72, "Fourth"}, {110, "trial"}}));
    lines.push_back(placed_line(184, {{72, "of"}, {88, "2021"}}));
    block(172, {{}, {"Costa", "Rica"}, {"twice", "again"}});
    CHECK(stored_order(lines) == with(kTrials, {"Fourth trial of 2021 | Costa Rica | twice again"}));

    // A table cannot end inside a block: the lines of its last row ("all the others as") stand between the others.
    lines = {placed_line(100, {{72, "Number"}, {158, "Access"}, {330, "Name"}}),
             placed_line(112, {{72, "0x001"}, {158, "SRW"}, {330, "fflags"}}),
             placed_line(124, {{72, "0x002"}, {158, "SRW"}, {330, "frm"}}),
             placed_line(136, {{72, "0x003"}, {158, "SRW"}, {330, "fcsr"}})};
    block(148, {{"0x100", "0x104", "0x105", "0x106"}, {}, {"sstatus", "sie", "stvec", "well"}});
    lines[7] = placed_line(184, {{72, "all"}, {94, "the"}, {116, "others"}, {152, "as"}});
    for (int i = 0; i < 4; ++i) lines.insert(lines.begin() + 8 + i, text_in(170, 148.0f + 12.0f * static_cast<float>(i), "SRW"));
    CHECK_EQ(stored_tables(lines), std::size_t{0});
}

TEST(stored_order_splits_two_columns_set_tight_where_the_other_rows_have_the_space) {
    // 11 and 9 points before "1.9" and "0.4": less than a sure gap. The place between the columns is where no
    // word stands, not inside "time" or "up". The two header rows run across two columns and stay whole.
    std::vector<Line> lines = {placed_line(82, {{150, "Given"}, {180.5f, "as"}, {194.5f, "numbers:"}, {300, "Given"}, {330.5f, "as:"}}),
                               placed_line(100, {{150, "Mean"}, {175, "and"}, {194.5f, "deviation"}, {300, "Range"}}),
                               text_in(72, 112, "Falls"),
                               text_in(72, 124, "indoors"),
                               placed_line(112, {{148, "4.1"}, {220, "0.3"}, {300, "2-9"}}),
                               placed_line(136, {{72, "At"}, {88.5f, "any"}, {115, "time"}, {148, "1.9"}, {220, "0.2"}, {300, "1-4"}}),
                               placed_line(148, {{72, "On"}, {88.5f, "stairs"}, {128, "up"}, {148, "0.4"}, {220, "0.1"}, {300, "0-1"}}),
                               placed_line(160, {{72, "Deaths"}, {148, "0.2"}, {220, "0.1"}, {300, "0-1"}})};
    CHECK(stored_order(lines) == (Rows{" | Given as numbers: |  | Given as:", " | Mean and deviation |  | Range", "Falls indoors | 4.1 | 0.3 | 2-9", "At any time | 1.9 | 0.2 | 1-4", "On stairs up | 0.4 | 0.1 | 0-1", "Deaths | 0.2 | 0.1 | 0-1"}));
}

TEST(stored_order_splits_two_columns_set_tight_in_every_row) {
    // 12 points between the two numbers, in no row a sure gap; "not measured" stands across the place.
    std::vector<Line> lines = {placed_line(100, {{72, "Study"}, {195, "Before"}, {240, "After"}, {330, "Range"}}),
                               text_in(72, 112, "First"),
                               text_in(72, 124, "trial"),
                               placed_line(112, {{200, "0.51"}, {234, "0.53"}, {330, "2-9"}}),
                               placed_line(136, {{72, "Second"}, {200, "0.63"}, {234, "0.58"}, {330, "1-4"}}),
                               placed_line(148, {{72, "Third"}, {200, "not"}, {222, "measured"}, {330, "none"}}),
                               placed_line(160, {{72, "Fourth"}, {200, "1.10"}, {234, "1.22"}, {330, "0-1"}})};
    CHECK(stored_order(lines) == (Rows{"Study | Before | After | Range", "First trial | 0.51 | 0.53 | 2-9", "Second | 0.63 | 0.58 | 1-4", "Third | not measured |  | none", "Fourth | 1.10 | 1.22 | 0-1"}));

    // Two rows of text set wide have the same space by chance: more words stand across it than rows have it.
    lines = trials();
    lines.push_back(placed_line(172, {{72, "Fourth"}, {200, "Peru"}, {330, "no"}, {352, "change"}}));
    lines.push_back(placed_line(184, {{72, "Fifth"}, {200, "Cuba"}, {330, "at"}, {352, "most"}}));
    lines.push_back(placed_line(196, {{72, "Sixth"}, {200, "Iran"}, {330, "twice"}, {363, "again"}}));
    CHECK(stored_order(lines) == with(kTrials, {"Fourth | Peru | no change", "Fifth | Cuba | at most", "Sixth | Iran | twice again"}));
}

TEST(stored_order_ends_a_table_before_the_text_under_it) {
    // One line across the columns, a paragraph, a heading, a caption: none of them is a row.
    const Line across = placed_line(172, {{72, "The"}, {94, "trials"}, {132, "were"}, {159, "small,"}, {197, "and"}, {219, "the"}, {241, "falls"}, {273, "were"}, {300, "few"}, {322, "in"}, {338.5f, "1999."}});
    std::vector<Line> lines = trials();
    lines.push_back(across);
    CHECK(stored_order(lines) == with(kTrials, {across.text}));

    // A gap only one row has is no place between two columns: "see" and "text" are one cell. As the last line,
    // a row that does not keep to the columns is none.
    lines = trials();
    lines.push_back(placed_line(172, {{72, "Fourth"}, {200, "Peru"}, {330, "see"}, {400, "text"}}));
    CHECK(stored_order(lines) == with(kTrials, {"Fourth Peru see text"}));
    lines.push_back(placed_line(184, {{72, "Fifth"}, {200, "Cuba"}, {330, "same"}}));
    CHECK(stored_order(lines) == with(kTrials, {"Fourth | Peru | see text", "Fifth | Cuba | same"}));

    // Text to the right of the table that begins far above its last row (the next column of the page), text over it,
    // to the left of it, and far below.
    lines = trials();
    lines.push_back(placed_line(40, {{430, "Next"}, {457.5f, "column"}}));
    CHECK(stored_order(lines) == with(kTrials, {"Next column"}));
    lines.back() = text_in(330, 60, "Review");
    CHECK(stored_order(lines) == with(kTrials, {"Review"}));
    lines.back() = text_in(20, 130, "Note");
    CHECK(stored_order(lines) == with(kTrials, {"Note"}));
    lines.back() = text_in(430, 700, "17");
    CHECK(stored_order(lines) == with(kTrials, {"17"}));

    // A table that stands above it on the page is another one.
    lines = trials();
    for (Line l : trials()) {
        l.baseline -= 80;
        lines.push_back(l);
    }
    CHECK_EQ(stored_tables(lines), std::size_t{2});

    // Two lines of a paragraph, and the next table under them.
    lines = trials();
    lines.push_back(across);
    const auto next_table = [&](float down) {
        for (Line l : trials()) {
            l.baseline += down;
            l.y0 += down;
            l.y1 += down;
            lines.push_back(l);
        }
    };
    lines.push_back(placed_line(184, {{72, "Only"}, {99, "one"}, {121, "of"}, {137, "them"}, {164, "had"}, {186, "more"}, {213, "than"}, {240, "ten"}, {262, "people."}}));
    next_table(120);
    CHECK(stored_order(lines) == with(with(kTrials, {across.text, lines[9].text}), kTrials));

    // A heading, a little larger than the text of the tables.
    lines = trials();
    lines.push_back(placed_line(184, {{72, "Later"}, {110, "trials"}}, 11.5f));
    next_table(120);
    CHECK(stored_order(lines) == with(with(kTrials, {"Later trials"}), kTrials));

    // A caption in the size of the tables.
    lines = trials();
    lines.push_back(placed_line(184, {{72, "Table"}, {105, "2."}, {121, "Later"}, {159, "trials."}}));
    next_table(120);
    CHECK(stored_order(lines) == with(with(kTrials, {"Table 2. Later trials."}), kTrials));
}

TEST(stored_order_text_of_another_size_is_no_cell) {
    // The caption right above the header, and a paragraph to the left of the table that ends lower than the
    // header stands ("Sites" begins back up beside it).
    std::vector<Line> lines = {placed_line(100, {{72, "Table"}, {108, "1."}, {126, "Trials"}}, 11.5f),
                               text_in(72, 112, "Study"),
                               text_in(200, 106, "Country"),
                               placed_line(118, {{200, "or"}, {216, "region"}}),
                               text_in(330, 112, "Result"),
                               placed_line(130, {{72, "First"}, {200, "Norway"}, {330, "fewer"}}),
                               placed_line(142, {{72, "Second"}, {200, "Spain"}, {330, "same"}}),
                               placed_line(154, {{72, "Third"}, {200, "Chile"}, {330, "more"}})};
    const Rows rows = {"Study | Country or region | Result", "First | Norway | fewer", "Second | Spain | same", "Third | Chile | more"};
    CHECK(stored_order(lines) == with({"Table 1. Trials"}, rows));
    std::ranges::rotate(lines, lines.begin() + 1);
    lines.back() = placed_line(142, {{20, "Trials"}}, 7.5f);
    std::ranges::rotate(lines, lines.end() - 1);
    lines.insert(lines.begin(), placed_line(133, {{20, "All"}}, 7.5f));
    CHECK(stored_order(lines) == with({"All", "Trials"}, rows));
}

TEST(stored_order_joins_a_word_that_fills_its_narrow_column) {
    // "DEFAU / LT" fills its column and the next one is near. "ITGAM / CFP" are two names: the next column is far.
    const auto table = [](const char* a, const char* b, float second) {
        return std::vector<Line>{placed_line(100, {{72, "Name"}, {second, "Reset"}, {330, "Use"}}),
                                 text_in(72, 112, a),
                                 text_in(72, 124, b),
                                 placed_line(112, {{second, "0"}, {330, "none"}}),
                                 placed_line(136, {{72, "MUX"}, {second, "1"}, {330, "pins"}}),
                                 placed_line(148, {{72, "ODT"}, {second, "0"}, {330, "pads"}})};
    };
    CHECK_EQ(stored_order(table("DEFAU", "LT", 124))[1], std::string("DEFAULT | 0 | none"));
    CHECK_EQ(stored_order(table("ITGAM", "CFP", 200))[1], std::string("ITGAM CFP | 0 | none"));
}

// A line of running text: words with a usual space between them.
Line running(float x, float baseline, const char* text) {
    Line line = text_in(x, baseline, text);
    for (std::size_t i = line.text.find(' '); i != std::string::npos; i = line.text.find(' ', i + 1)) {
        line.space_begin.push_back(x + 5.5f * static_cast<float>(i));
        line.space_end.push_back(line.space_begin.back() + 5.5f);
        line.space_spans.push_back(5.5f);
    }
    return line;
}

TEST(stored_order_columns_of_running_text_are_no_table) {
    // Three columns of text on a page, with as many lines each at the same heights: stored like a block of cells.
    std::vector<Line> lines = {running(72, 100, "The patient was sent to"),  running(72, 112, "the clinic after a week"), running(72, 124, "with pain in his arm. He"),
                               running(240, 100, "was seen by two doctors"), running(240, 112, "who found no cause of it"), running(240, 124, "and sent him home again."),
                               running(408, 100, "After two more weeks the"), running(408, 112, "pain was gone. Nobody at"), running(408, 124, "the clinic knows why it")};
    CHECK_EQ(stored_tables(lines), std::size_t{0});
}

TEST(stored_order_leaves_lines_alone_that_are_no_table) {
    // Two columns, too few rows, no cell that begins back up beside the last one.
    std::vector<Line> lines = trials();
    for (Line& l : lines) {
        if (!l.gaps.empty()) l = placed_line(l.baseline, {{l.x0, "Alpha"}, {330, "Beta"}});
    }
    CHECK_EQ(stored_tables(lines), std::size_t{0});
    lines = trials();
    lines.resize(5);
    CHECK_EQ(stored_tables(lines), std::size_t{0});

    // Rows that do not agree on their columns.
    lines = trials();
    for (float y = 172; y < 220; y += 24) {
        lines.push_back(placed_line(y, {{72, "both"}, {99.5f, "of"}, {116, "these"}, {149, "trials"}, {187.5f, "were"}, {215, "small"}, {330, "no"}}));
        lines.push_back(placed_line(y + 12, {{72, "Study"}, {200, "Peru"}, {330, "same"}}));
    }
    CHECK_EQ(stored_tables(lines), std::size_t{0});

    // More cells than a table has: that would take too long.
    lines = trials();
    for (float y = 172; y < 25000; y += 12) lines.push_back(placed_line(y, {{72, "Other"}, {200, "Peru"}, {330, "same"}}));
    CHECK_EQ(stored_tables(lines), std::size_t{0});

    // Lines of a figure, of another table, of a picture that was recognised.
    lines = trials();
    for (Line& l : lines) l.figure = 1;
    CHECK_EQ(stored_tables(lines), std::size_t{0});
    lines = trials();
    for (Line& l : lines) l.ocr = Line::Ocr::Picture;
    CHECK_EQ(stored_tables(lines), std::size_t{0});
    lines = trials();
    for (Line& l : lines) l.cells = {l.text, "", ""};
    CHECK_EQ(stored_tables(lines), std::size_t{0});
}

TEST(stream_a_line_with_nothing_in_the_first_column_is_the_rest_of_the_row_above) {
    // Rows set apart (16 points) whose cells wrap (12 points): the line under CAN_FD_CONT holds the
    // rest of the name and of the description.
    auto make = [] {
        std::vector<Line> lines;
        lines.push_back(placed_line(100, {{72, "Offset"}, {130, "Name"}, {230, "Mode"}, {300, "Access"}, {380, "Description"}}));
        lines.push_back(placed_line(116, {{72, "0x000"}, {130, "Control"}, {230, "CTRL"}, {300, "RW"}, {380, "Enables"}, {421, "the"}}));
        lines.push_back(placed_line(132, {{72, "0x004"}, {130, "Status"}, {230, "STAT"}, {300, "RO"}, {380, "Shows"}, {411, "flags"}}));
        lines.push_back(placed_line(148, {{72, "0x018"}, {130, "CAN_FD_CONT"}, {230, "CFCS"}, {300, "RW"}, {380, "Write"}, {411, "one"}}));
        lines.push_back(placed_line(160, {{130, "ROL_STATUS"}, {380, "to"}, {394, "clear"}}));
        lines.push_back(placed_line(176, {{72, "0x01C"}, {130, "Receive"}, {230, "RXD"}, {300, "RO"}, {380, "Reads"}, {414, "data"}}));
        return lines;
    };
    std::vector<Line> lines = make();
    mark_table_columns(lines, {});
    CHECK_EQ(int(lines[4].continues), 1);
    CHECK_EQ(int(lines[3].continues), 0);
    const auto paragraphs = build_paragraphs(lines, 1.2f);
    REQUIRE(paragraphs.size() == 1);
    CHECK(paragraphs[0].kind == ParagraphKind::Rows);
    CHECK(paragraphs[0].text.contains("\n0x018 | CAN_FD_CONTROL_STATUS | CFCS | RW | Write one to clear\n0x01C | Receive"));

    // The same line with a number in a cell is a row of its own (a value under a value).
    std::vector<Line> numbers = make();
    numbers[4] = placed_line(160, {{130, "ROL_STATUS"}, {300, "2"}, {380, "to"}, {394, "clear"}});
    mark_table_columns(numbers, {});
    CHECK_EQ(int(numbers[4].continues), 0);
}

TEST(stream_cells_set_in_the_middle_of_tall_rows_get_their_first_line_from_the_line_above) {
    // The name wraps over two lines, the offset and the acronym stand between them: the line above
    // them begins the cells of the row, the line below goes on.
    std::vector<Line> lines;
    lines.push_back(placed_line(100, {{72, "Offset"}, {130, "Name"}, {230, "Mode"}, {300, "Access"}, {380, "Description"}}));
    lines.push_back(placed_line(120, {{72, "0x000"}, {130, "Control"}, {230, "CTRL"}, {300, "RW"}, {380, "Enables"}, {421, "it"}}));
    lines.push_back(placed_line(142, {{130, "CAN_FD_CONT"}, {380, "Write"}, {411, "one"}}));
    lines.push_back(placed_line(150, {{72, "0x018"}, {230, "CFCS"}, {300, "RW"}}));
    lines.push_back(placed_line(158, {{130, "ROL_STATUS"}, {380, "to"}, {394, "clear"}}));
    lines.push_back(placed_line(180, {{72, "0x01C"}, {130, "Receive"}, {230, "RXD"}, {300, "RO"}, {380, "Reads"}, {414, "data"}}));
    mark_table_columns(lines, {});
    CHECK_EQ(int(lines[2].continues), 2);
    CHECK_EQ(int(lines[4].continues), 1);
    const auto paragraphs = build_paragraphs(lines, 1.2f);
    REQUIRE(paragraphs.size() == 1);
    CHECK(paragraphs[0].text.contains("\n0x018 | CAN_FD_CONTROL_STATUS | CFCS | RW | Write one to clear\n0x01C | Receive"));
}

TEST(stream_a_heading_between_two_tables_is_not_the_rest_of_a_cell) {
    std::vector<Line> lines;
    lines.push_back(placed_line(100, {{72, "Pin"}, {130, "Name"}, {230, "Description"}}));
    lines.push_back(placed_line(116, {{72, "1"}, {130, "VIN"}, {230, "Supply"}}));
    lines.push_back(placed_line(132, {{72, "2"}, {130, "GND"}, {230, "Ground"}}));
    Line heading = placed_line(150, {{72, "X2"}, {95, "Contactor"}, {150, "outputs"}}, 14);
    heading.bold = true;
    lines.push_back(heading);
    lines.push_back(placed_line(170, {{72, "Pin"}, {130, "Name"}, {230, "Description"}}));
    lines.push_back(placed_line(186, {{72, "1"}, {130, "HV1_OUT"}, {230, "Coil"}}));
    lines.push_back(placed_line(202, {{72, "2"}, {130, "HV1_MIRROR"}, {230, "Contact"}}));
    mark_table_columns(lines, {});
    CHECK(!lines[3].table);
    CHECK_EQ(int(lines[3].continues), 0);
}

TEST(stream_the_second_line_of_a_header_over_two_levels_is_not_the_rest_of_the_first) {
    std::vector<Line> lines;
    lines.push_back(placed_line(100, {{72, "Signal"}, {130, "Setup"}, {160, "time"}, {260, "Hold"}, {290, "time"}}));
    lines.push_back(placed_line(112, {{130, "Min"}, {200, "Max"}, {260, "Min"}, {330, "Max"}}));
    lines.push_back(placed_line(128, {{72, "DATA0"}, {130, "1.2"}, {200, "3.4"}, {260, "0.5"}, {330, "1.1"}}));
    lines.push_back(placed_line(140, {{72, "DATA1"}, {130, "1.3"}, {200, "3.5"}, {260, "0.5"}, {330, "1.2"}}));
    lines.push_back(placed_line(152, {{72, "ADDR"}, {130, "2.0"}, {200, "4.1"}, {260, "0.8"}, {330, "1.6"}}));
    mark_table_columns(lines, {});
    CHECK_EQ(int(lines[1].continues), 0);
}

TEST(stream_a_table_set_in_a_monospace_font_is_a_table_and_a_listing_is_not) {
    std::vector<Line> lines;
    lines.push_back(placed_line(100, {{72, "Signal"}, {172, "Pin"}, {252, "Mode"}}));
    lines.push_back(placed_line(112, {{72, "TXD"}, {172, "A1"}, {252, "output"}}));
    lines.push_back(placed_line(124, {{72, "RXD"}, {172, "A2"}, {252, "input"}}));
    lines.push_back(placed_line(136, {{72, "RTS"}, {172, "B1"}, {252, "output"}}));
    for (Line& l : lines) l.font = 1;
    SectionOptions options;
    options.fonts = {FontFacts{}, FontFacts{true, 0.6f}};
    const std::vector<char> mono(lines.size(), 1);
    const std::vector<char> rows = monospace_table_rows(lines, mono);
    CHECK(std::ranges::all_of(rows, [](char c) { return c != 0; }));
    mark_table_columns(lines, std::vector<char>(lines.size(), 0));   // as the converter does, with the rows taken out of the listing mask
    const auto paragraphs = build_paragraphs(lines, 1.2f, options);
    REQUIRE(paragraphs.size() == 1);
    CHECK(paragraphs[0].kind == ParagraphKind::Rows);
    CHECK(paragraphs[0].text.starts_with("Signal | Pin | Mode\nTXD | A1 | output"));

    // A listing: indented lines with at most one gap are code, with the spacing of the page.
    std::vector<Line> code;
    code.push_back(placed_line(100, {{72, "int"}, {95, "main()"}, {135, "{"}}));
    code.push_back(placed_line(112, {{90, "return"}, {125, "0;"}}));
    code.push_back(placed_line(124, {{72, "}"}}));
    for (Line& l : code) l.font = 1;
    CHECK(std::ranges::none_of(monospace_table_rows(code, std::vector<char>(code.size(), 1)), [](char c) { return c != 0; }));
}

// ---- headings ---------------------------------------------------------------

TEST(section_numbers_are_parsed) {
    std::string_view rest;
    auto n = parse_section_number("5.2.1 Clock tree", rest);
    CHECK(n && n->parts == std::vector<int>({5, 2, 1}) && n->text == "5.2.1" && rest == "Clock tree");
    n = parse_section_number("3. Charging", rest);
    CHECK(n && n->parts == std::vector<int>({3}) && n->text == "3" && rest == "Charging");
    n = parse_section_number("A.1 Status register", rest);
    CHECK(n && n->parts == std::vector<int>({1000, 1}) && n->text == "A.1");
    n = parse_section_number("Appendix B Register map", rest);
    CHECK(n && n->keyword && n->parts == std::vector<int>({1001}) && rest == "Register map");
    n = parse_section_number("Chapter 3: Clocks", rest);
    CHECK(n && n->keyword && n->parts == std::vector<int>({3}) && rest == "Clocks");

    CHECK(!parse_section_number("2024 Annual report", rest));       // a year, not a section
    CHECK(!parse_section_number("3.3V supply", rest));              // no space after the number
    CHECK(!parse_section_number("Section describes the bus", rest));
    CHECK(!parse_section_number("The quick brown fox", rest));
    CHECK(!parse_section_number("5.", rest));
}

TEST(a_bar_may_stand_between_a_section_number_and_its_title) {
    std::string_view rest;
    auto n = parse_section_number("1 | INTRODUCTION", rest);
    CHECK(n && n->parts == std::vector<int>({1}) && n->text == "1" && rest == "INTRODUCTION");
    n = parse_section_number("2.3 | Statistical analysis", rest);
    CHECK(n && n->parts == std::vector<int>({2, 3}) && n->text == "2.3" && rest == "Statistical analysis");
    // Two bars: a row of a table drawn with characters. A bar with nothing after it: no title.
    n = parse_section_number("1 | Fuse | 32 A", rest);
    CHECK(n && rest == "| Fuse | 32 A");
    n = parse_section_number("1 |", rest);
    CHECK(n && rest == "|");

    // An article whose headings are set like this, in the size and weight of the text.
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text) {
        lines.push_back(make_line(0, std::move(text), y));
        y += 13;
    };
    for (const char* heading : {"1 | INTRODUCTION", "2 | METHODS", "2.1 | Patients", "3 | RESULTS"}) {
        add(heading);
        for (int k = 0; k < 6; ++k) add("Body text line that reaches the right margin of the page, as most lines do here.");
    }
    for (const char* row : {"1 | Fuse | 32 A", "2 | Relay | 40 A", "3 | Cable | 50 A"}) add(row);
    const HeadingResult result = detect_headings(lines, {}, {});
    const std::vector<std::string> expected = {"1 | INTRODUCTION", "2 | METHODS", "2.1 | Patients", "3 | RESULTS"};
    REQUIRE(titles(result.headings) == expected);
    CHECK_EQ(result.headings[2].level, 2);
}

TEST(numbering_sequence_rules) {
    const auto follows = [](std::vector<int> a, std::vector<int> b) { return is_successor(a, b); };
    CHECK(follows({2, 1}, {2, 2}));
    CHECK(follows({2, 1}, {2, 1, 1}));
    CHECK(follows({2, 1, 3}, {2, 2}));
    CHECK(follows({2, 9}, {3}));
    CHECK(follows({1000}, {1000, 1}));
    CHECK(!follows({2, 1}, {3, 3}));
    CHECK(!follows({2, 1}, {2, 3}));
    CHECK(!follows({2}, {2}));
}

TEST(headings_from_text_follow_style_and_sequence) {
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, float size = 10, bool bold = false) {
        lines.push_back(make_line(0, std::move(text), y, size, bold));
        y += 20;
    };
    add("ACME Controller", 28, true);                       // cover title: a style of its own
    add("1 Introduction ........ 3");                       // table of contents entry
    add("Revision history", 16, true);                      // unnumbered, set like a heading
    add("First release of this manual.");
    add("1 Introduction", 16, true);
    add("The controller supervises the power stage.");
    add("1. Connect the cable and power on.");              // numbered list item, body style
    add("1.1 Scope", 13, true);
    add("This manual covers the controller board.");
    add("3.3 V supply", 13, true);                          // bold table cell, breaks the sequence
    add("1.2 Terms", 13, true);
    add("EVSE means electric vehicle supply equipment.");
    add("2 DERATE R Derating is active", 13, true);         // bold table row that would fit the sequence
    lines.back().gaps = {1, 8, 10};
    add("2 Electrical characteristics", 16, true);
    add("More body text follows here to set the body size.");

    const HeadingResult result = detect_headings(lines, {}, {});
    CHECK(result.source == HeadingSource::Numbering);
    CHECK(result.body_size == 10.0f);
    const std::vector<std::string> expected = {"Revision history", "1 Introduction", "1.1 Scope",
                                               "1.2 Terms", "2 Electrical characteristics"};
    REQUIRE(titles(result.headings) == expected);
    CHECK_EQ(result.headings[0].level, 1);
    CHECK_EQ(result.headings[2].level, 2);
    CHECK_EQ(result.headings[2].number, std::string("1.1"));
}

TEST(headings_from_a_printed_table_of_contents) {
    // A web page printed to PDF: the contents list several entries on a line
    // (one hidden under a bar of the page), and the headings in the text have
    // no numbers.
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, float size = 10) {
        lines.push_back(make_line(0, std::move(text), y, size));
        y += 20;
    };
    add("Charge Controller Datasheet", 20);
    add("Table of contents");
    add("1 Table of contents 2 Revisions 3 Introduction 3.1 Intention 3.2 PCB");
    add("3.3 Housing 4 Architecture 4.1 iMX93 Processor");
    add("4.2 Coprocessor 6 Operational");       // 5 is hidden on the page
    add("Defines");                               // a bar of the page, not part of a title
    add("7.2 Recommended operating conditions 8 Pinouts 8.1X1-CCS1");
    add("Revisions", 14);
    add("Initial release.");
    add("Introduction", 14);
    add("Intention", 12);
    add("The controller is meant for chargers. The PCB is described below.");
    add("PCB", 12);
    add("Housing", 12);
    add("The housing is made of metal.");
    add("Architecture", 14);
    add("iMX93 Processor", 12);
    add("Coprocessor", 12);
    add("Operational", 14);
    add("Recommended operating conditions", 12);
    add("Pinouts", 14);
    add("X1-CCS1", 12);
    add("Pin 1 is CP.");

    const HeadingResult result = detect_headings(lines, {}, {});
    CHECK(result.source == HeadingSource::Contents);
    CHECK_EQ(result.contents_entries, std::size_t{13});
    const std::vector<std::string> expected = {
        "2 Revisions",  "3 Introduction",    "3.1 Intention",       "3.2 PCB",
        "3.3 Housing",  "4 Architecture",    "4.1 iMX93 Processor", "4.2 Coprocessor",
        "6 Operational", "7.2 Recommended operating conditions", "8 Pinouts", "8.1 X1-CCS1"};
    REQUIRE(titles(result.headings) == expected);
    CHECK_EQ(result.headings[3].number, std::string("3.2"));
    CHECK_EQ(result.headings[3].level, 2);
    CHECK_EQ(result.headings[3].line_index, std::size_t{12});   // the line "PCB", not the word in the sentence
    CHECK(result.headings[9].source == HeadingSource::Contents);

    // A numbered list is no table of contents: its items are not found again as titles.
    std::vector<Line> list;
    y = 100;
    for (const char* t : {"Steps:", "1 Open 2 Plug in 3 Start 4 Wait 5 Stop 6 Unplug 7 Close", "That is all."}) {
        list.push_back(make_line(0, t, y));
        y += 20;
    }
    CHECK(detect_headings(list, {}, {}).source != HeadingSource::Contents);
}

TEST(bold_at_text_size_marks_a_heading) {
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, bool bold = false) {
        lines.push_back(make_line(0, std::move(text), y, 10, bold));
        y += 20;
    };
    add("1 Scope", true);
    add("This manual covers the controller board. The contactor has");
    add("2 poles and a coil");                       // a line of text that starts with a number
    add("2 Supply", true);
    add("The logic supply is 3.3 V and the coil supply is 12 V.");
    add("3 Limits", true);
    add("All limits apply over the full temperature range.");

    const HeadingResult result = detect_headings(lines, {}, {});
    const std::vector<std::string> expected = {"1 Scope", "2 Supply", "3 Limits"};
    CHECK(titles(result.headings) == expected);
}

TEST(bold_means_nothing_when_all_the_text_is_bold) {
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text) {
        lines.push_back(make_line(0, std::move(text), y, 10, true));
        y += 20;
    };
    add("1 Scope");
    add("1. Connect the cable and switch the controller on.");
    add("2. Wait until the green lamp is on.");
    add("2 Supply");
    add("The logic supply is 3.3 V and the coil supply is 12 V.");
    add("3 Limits");
    add("All limits apply over the full temperature range.");

    const HeadingResult result = detect_headings(lines, {}, {});
    const std::vector<std::string> expected = {"1 Scope", "2 Supply", "3 Limits"};
    CHECK(titles(result.headings) == expected);
}

TEST(a_heading_right_after_a_numbered_list_is_kept) {
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, float size = 10, bool bold = false) {
        lines.push_back(make_line(0, std::move(text), y, size, bold));
        y += 20;
    };
    add("1 Introduction", 16, true);
    add("The procedure has five steps, which are listed here in their order.");
    add("1. Open the front cover");
    add("2. Loosen the four screws");
    add("3. Pull out the controller board");
    add("4. Put in the new board");
    add("5. Close the front cover");
    add("1.1 Scope", 13, true);                      // directly below the list
    add("This manual covers the controller board, hardware revision C.");
    add("1.2 Terms", 13, true);
    add("EVSE means electric vehicle supply equipment in this manual.");

    const HeadingResult result = detect_headings(lines, {}, {});
    const std::vector<std::string> expected = {"1 Introduction", "1.1 Scope", "1.2 Terms"};
    CHECK(titles(result.headings) == expected);
}

TEST(a_short_table_of_contents_is_known_by_its_page_numbers) {
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, float size = 10, bool bold = false) {
        lines.push_back(make_line(0, std::move(text), y, size, bold));
        y += 24;
    };
    // Three entries only, set like headings; a wide gap stands before each page number.
    add("1 Introduction 3", 16, true);
    lines.back().gaps = {14};
    add("2 Supply 4", 16, true);
    lines.back().gaps = {8};
    add("3 Limits 6", 16, true);
    lines.back().gaps = {8};
    add("Plain text between the contents and the first chapter.");
    for (const char* heading : {"1 Introduction", "2 Supply", "3 Limits"}) {
        add(heading, 16, true);
        add("Body text of this chapter, long enough to count as text.");
        add("A second line of body text under the same heading here.");
    }
    const HeadingResult result = detect_headings(lines, {}, {});
    const std::vector<std::string> expected = {"1 Introduction", "2 Supply", "3 Limits"};
    CHECK(titles(result.headings) == expected);

    // The same with dots that lead to the page number instead of a gap.
    lines[0] = make_line(0, "1 Introduction .......... 3", lines[0].baseline, 16, true);
    lines[1] = make_line(0, "2 Supply . . . . . . . . 4", lines[1].baseline, 16, true);
    lines[2] = make_line(0, "3 Limits ................ 6", lines[2].baseline, 16, true);
    CHECK(titles(detect_headings(lines, {}, {}).headings) == expected);
}

TEST(a_title_may_start_with_a_count_when_set_as_a_heading) {
    std::vector<Line> lines;
    float y = 100;
    const auto add_body = [&] {
        lines.push_back(make_line(0, "Body text in the ordinary size, long enough to be the common one.", y));
        y += 20;
        lines.push_back(make_line(0, "A second line of body text keeps ten point the most common size.", y));
        y += 20;
    };
    lines.push_back(make_line(0, "02. HOW IT COMPARES", y, 13, true));
    y += 20;
    add_body();
    lines.push_back(make_line(0, "03. 3 REAL THINGS PEOPLE BUILT", y, 13, true));   // set as a heading
    y += 20;
    add_body();
    lines.push_back(make_line(0, "2. 5 V supply on the board", y));                  // plain text: no heading
    y += 20;
    add_body();
    lines.push_back(make_line(0, "04. THE PATTERN", y, 13, true));
    y += 20;
    add_body();

    const HeadingResult result = detect_headings(lines, {}, {});
    const std::vector<std::string> expected = {"02. HOW IT COMPARES", "03. 3 REAL THINGS PEOPLE BUILT",
                                               "04. THE PATTERN"};
    CHECK(titles(result.headings) == expected);
}

TEST(numbered_sentences_are_not_titles) {
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text) {         // everything here is set like a heading
        lines.push_back(make_line(0, std::move(text), y, 13, true));
        y += 20;
    };
    const auto add_body = [&] {
        lines.push_back(make_line(0, "Body text in the ordinary size, long enough to be the common one.", y));
        y += 20;
        lines.push_back(make_line(0, "A second line of body text keeps ten point the most common size.", y));
        y += 20;
    };
    add("4.1 Outputs");
    add_body();
    // More than twenty words:
    add("4.2 It is the case that an output may be on or off at any time and so is the fan of the unit by the way");
    add("4.2 Inputs");
    add_body();
    add("4.3 The inputs are filtered,");                                  // ends with a comma
    add("4.3 Faults");
    add_body();
    add("4.4 A fault is stored until the next reset of the controller board by the user.");   // a long sentence
    add("4.4 Service");
    add_body();

    const HeadingResult result = detect_headings(lines, {}, {});
    const std::vector<std::string> expected = {"4.1 Outputs", "4.2 Inputs", "4.3 Faults", "4.4 Service"};
    CHECK(titles(result.headings) == expected);
}

TEST(a_numbered_cell_of_a_table_row_is_no_heading) {
    // "3 auth_srv_payload_field" in the column "Tag #", set in a monospace
    // font, numbered on from the heading "2 Auth": the other cells of its
    // row stand beside it on its line.
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, float size = 10, bool bold = false, float x0 = 72) {
        lines.push_back(make_line(0, std::move(text), y, size, bold, x0));
        lines.back().font = 1;   // the font of the text
        y += 20;
    };
    add("1 Introduction", 16, true);
    add("The controller supervises the power stage.");
    add("2 Auth", 16, true);
    add("Tag # Field Name Wire Type");
    for (int tag = 3; tag < 8; ++tag) {
        add(std::to_string(tag) + " auth_payload_field", 10, false, 58);
        lines.back().font = 3;   // another font than the text
        lines.push_back(make_line(0, "Varint uint64 OPTIONAL", lines.back().baseline, 10, false, 220));
        lines.back().font = 1;
    }
    add("3 Users", 16, true);
    add("More body text follows here to set the body size.");
    add("More body text follows here to set the body size.");
    const HeadingResult result = detect_headings(lines, {}, {});
    const std::vector<std::string> expected = {"1 Introduction", "2 Auth", "3 Users"};
    CHECK(titles(result.headings) == expected);
}

TEST(register_headings_carry_the_number_of_their_section) {
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, float size = 7.5f, bool bold = false) {
        lines.push_back(make_line(0, std::move(text), y, size, bold));
        y += 16;
    };
    add("30. I2C Controller", 13, true);
    add("The controller has registers. Their fields are listed below in tables.");
    add("30.2 Bitfield Field Specifications", 10.5f, true);
    add("Register 30.2.1: I2C_REG_0 (Offset: 0x0000)", 10.5f);
    add("Bits Field Name Access Reset Functional Description");
    add("Register 30.2.2: I2C_REG_1 (Offset: 0x0004)", 10.5f);
    add("Bits Field Name Access Reset Functional Description");
    add("Register 30.2.3: I2C_REG_2 (Offset: 0x0008)", 10.5f);
    add("Bits Field Name Access Reset Functional Description");
    const HeadingResult result = detect_headings(lines, {}, {});
    REQUIRE(result.headings.size() == 5);
    CHECK_EQ(result.headings[2].title, std::string("Register 30.2.1: I2C_REG_0 (Offset: 0x0000)"));
    CHECK_EQ(result.headings[2].number, std::string("30.2.1"));
    CHECK_EQ(result.headings[2].level, 3);
}

TEST(smaller_headings_under_the_numbered_ones_are_headings_too) {
    // "Performance Characteristics Table" in 12 pt bold under "5.2 ..." in 15 pt.
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, float size = 10, bool bold = false) {
        lines.push_back(make_line(0, std::move(text), y, size, bold));
        y += 20;
    };
    for (int n = 1; n <= 3; ++n) {
        add(std::to_string(n) + ".1 Algorithm number " + std::to_string(n), 15, true);
        add("The algorithm solves a problem on graphs with weights on the edges.");
        add("Performance Characteristics Table", 12, true);
        add("The operations cost little time on the average over many steps.");
    }
    const HeadingResult result = detect_headings(lines, {}, {});
    REQUIRE(result.headings.size() == 6);
    CHECK_EQ(result.headings[1].title, std::string("Performance Characteristics Table"));
    CHECK_EQ(result.headings[1].level, 3);
    CHECK_EQ(result.headings[0].level, 2);
}

TEST(headings_join_wrapped_titles) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "4.2 Behaviour of the output stage during", 100, 13, true));
    lines.push_back(make_line(0, "a mains failure", 116, 13, true));
    lines.push_back(make_line(0, "Body text starts here and is long enough to matter.", 140));
    lines.push_back(make_line(0, "4.3 Restart", 180, 13, true));
    lines.push_back(make_line(0, "More body text so that ten point is the body size.", 200));
    lines.push_back(make_line(0, "4.4 Faults", 240, 13, true));
    const HeadingResult result = detect_headings(lines, {}, {});
    REQUIRE(result.headings.size() == 3);
    CHECK_EQ(result.headings[0].title, std::string("4.2 Behaviour of the output stage during a mains failure"));
    CHECK_EQ(result.headings[0].line_count, std::size_t{2});
}

TEST(headings_in_unstyled_text_need_a_short_line) {
    // Everything is set in one font, as in a PDF made from plain text.
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text) {
        lines.push_back(make_line(0, std::move(text), y));
        y += 13;
    };
    const auto add_body = [&](int count) {
        for (int i = 0; i < count; ++i) {
            add("Body text line that reaches the right margin of the page, as most lines do here.");
        }
    };
    add("1 Scope");
    add_body(8);
    add("2 Supply");
    add_body(4);
    // A full line of body text that happens to start with the next number.
    add("3 V is the lowest logic supply voltage at which the controller still starts up");
    add_body(8);
    add("3 Limits");
    add_body(4);

    const HeadingResult result = detect_headings(lines, {}, {});
    CHECK(result.source == HeadingSource::Numbering);
    const std::vector<std::string> expected = {"1 Scope", "2 Supply", "3 Limits"};
    REQUIRE(titles(result.headings) == expected);
    CHECK_EQ(result.headings[0].line_count, std::size_t{1});   // body lines are not pulled into the title
}

namespace {

// An article, line by line: sections with text below their heading, and a list of references.
struct Article {
    std::vector<Line> lines;
    float y = 100;

    void add(std::string text, float size = 10, bool bold = false) {
        lines.push_back(make_line(0, std::move(text), y, size, bold));
        y += 1.4f * size;
    }
    void section(std::string heading, float size = 10, bool bold = false) {
        add(std::move(heading), size, bold);
        for (int k = 0; k < 6; ++k) add("Body text line that reaches the right margin of the page, as most lines do here.");
    }
    void references(std::string title, float size = 10, bool bold = false, bool bold_entries = false) {
        add(std::move(title), size, bold);
        for (int k = 1; k <= 9; ++k) {
            add(std::to_string(k) + ". Smith J, Jones K. A paper about topic " + std::to_string(k), 10, bold_entries);
            add("in a journal with its year");
        }
    }
    std::vector<std::string> headings() const { return titles(detect_headings(lines, {}, {}).headings); }
};

}  // namespace

TEST(the_entries_of_a_list_of_references_are_no_headings) {
    // Everything in one style: the numbers of the list make the longer run.
    for (const char* title : {"References", "REFERENCES:", "Bibliography", "Literature Cited", "References and Notes"}) {
        Article a;
        for (const char* heading : {"1 Introduction", "2 Methods", "3 Results", "4 Discussion"}) a.section(heading);
        a.references(title);
        CHECK(a.headings() == std::vector<std::string>({"1 Introduction", "2 Methods", "3 Results", "4 Discussion"}));
    }
    Article numbered;
    for (const char* heading : {"1 Introduction", "2 Methods", "3 Results"}) numbered.section(heading);
    numbered.references("4 References");
    CHECK(numbered.headings() == std::vector<std::string>({"1 Introduction", "2 Methods", "3 Results", "4 References"}));

    // Headings without numbers, and entries whose first line (the authors) is bold.
    Article bold;
    for (const char* heading : {"Introduction", "Methods", "Results"}) bold.section(heading, 14, true);
    bold.references("References", 14, true, true);
    CHECK(bold.headings() == std::vector<std::string>({"Introduction", "Methods", "Results", "References"}));
}

TEST(headings_after_a_list_of_references_are_kept) {
    // Set like the headings before the list; and an appendix, in whatever style.
    Article styled;
    for (const char* heading : {"1 Scope", "2 Supply"}) styled.section(heading, 14, true);
    styled.references("References", 12, true);
    styled.section("3 Revision history", 14, true);
    styled.section("Appendix A Tables", 13, true);
    CHECK(styled.headings() ==
          std::vector<std::string>({"1 Scope", "2 Supply", "3 Revision history", "Appendix A Tables"}));

    // Everything in one style: the title of the list has a number, and the next one follows the list.
    Article plain;
    for (const char* heading : {"1 Scope", "2 Supply", "3 References"}) plain.section(heading);
    plain.section("4 Security");
    plain.section("5 Contact");
    CHECK(plain.headings() ==
          std::vector<std::string>({"1 Scope", "2 Supply", "3 References", "4 Security", "5 Contact"}));

    // Set like the title of the list: the numbered parts of a supplement.
    Article supplement;
    for (const char* heading : {"Introduction", "Methods", "Results"}) supplement.section(heading, 14, true);
    supplement.references("References", 14, true);
    for (const char* heading : {"1 More tables", "2 More figures", "3 More tests"}) supplement.section(heading, 14, true);
    CHECK(supplement.headings() == std::vector<std::string>({"Introduction", "Methods", "Results", "References",
                                                             "1 More tables", "2 More figures", "3 More tests"}));

    // No entry of a list has a number of two parts.
    Article deeper;
    for (const char* heading : {"1 Scope", "2 Supply"}) deeper.section(heading);
    deeper.references("3 References");
    deeper.section("3.1 Further reading");
    CHECK(deeper.headings() == std::vector<std::string>({"1 Scope", "2 Supply", "3 References", "3.1 Further reading"}));

    // "References" at the start of a manual: the documents it refers to, not a list at the end.
    Article manual;
    manual.section("References");
    for (const char* heading : {"1 Scope", "2 Supply", "3 Limits"}) manual.section(heading);
    CHECK(manual.headings() == std::vector<std::string>({"1 Scope", "2 Supply", "3 Limits"}));
}

TEST(a_table_of_contents_is_not_a_run_of_headings) {
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, float size = 10, bool bold = false) {
        lines.push_back(make_line(0, std::move(text), y, size, bold));
        y += 20;
    };
    // Contents page: bold entries without dot leaders, one per line.
    for (const char* entry : {"1 Introduction 3", "2 Supply 4", "3 Limits 6", "4 Faults 8", "5 Service 9"}) {
        add(entry, 11, true);
    }
    add("Plain text between the contents and the first chapter.");
    for (const char* heading : {"1 Introduction", "2 Supply", "3 Limits"}) {
        add(heading, 16, true);
        add("Body text of this chapter, long enough to count as text.");
        add("A second line of body text under the same heading here.");
    }
    const HeadingResult result = detect_headings(lines, {}, {});
    const std::vector<std::string> expected = {"1 Introduction", "2 Supply", "3 Limits"};
    CHECK(titles(result.headings) == expected);
}

TEST(headings_set_in_another_font_at_text_size) {
    // Font 1 is the text font, font 2 the heading font, font 3 the italic of a note.
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, std::uint16_t font, float size = 11) {
        Line line = make_line(0, std::move(text), y, size);
        line.font = font;
        lines.push_back(std::move(line));
        y += 14;
    };
    add("9.1. Base Vector Architecture", 2, 20);
    add("Body text of this section, set in the ordinary text font of the document.", 1);
    add("9.1.1. Constant Parameters", 2);                   // heading font, SAME size as the text
    add("Body text under the first subsection, again in the ordinary text font.", 1);
    add("9.1.1.1. Vector Registers", 2, 9);                 // heading font, SMALLER than the text
    add("More body text that is long enough to keep font 1 the most common font.", 1);
    add("More body text in the ordinary text font, so that it stays the common one.", 1);
    add("In particular, when the action is zero:", 3);      // a note in italics ...
    add("1. triggers can cause a breakpoint that is", 3);   // ... with a numbered list inside
    add("taken from the same mode.", 3);
    add("2. counters stop while the hart is halted", 3);
    add("and resume afterwards.", 3);
    add("3. the program buffer is left as it was", 3);
    add("by the last command.", 3);
    add("4. writes to this register are ignored", 3);
    add("until the next reset.", 3);
    add("5. reads return the value that was last", 3);
    add("written by the debugger.", 3);
    add("9.1.2. Programmer's Model", 2);
    add("Closing body text of the example, once more in the ordinary text font.", 1);
    add("And a last line of body text in the ordinary text font of the document.", 1);

    const HeadingResult result = detect_headings(lines, {}, {});
    const std::vector<std::string> expected = {"9.1. Base Vector Architecture", "9.1.1. Constant Parameters",
                                               "9.1.1.1. Vector Registers", "9.1.2. Programmer's Model"};
    REQUIRE(titles(result.headings) == expected);
    CHECK_EQ(result.headings[1].level, 3);
    CHECK_EQ(result.headings[2].level, 4);
}

TEST(titles_may_be_identifiers_but_not_bare_numbers) {
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, float size = 10, bool bold = false) {
        lines.push_back(make_line(0, std::move(text), y, size, bold));
        y += 20;
    };
    add("8.1 Support routines", 13, true);
    add("Body text that explains what the routines are for.");
    add("8.1.1 __arm_sme_state", 13, true);
    add("Body text that explains the first routine in detail.");
    add("8.1.2 64-bit mode", 13, true);
    add("Body text that explains the second topic in detail.");
    add("8.1.3 5 V", 13, true);                              // a value, not a title
    add("Body text at the end of this small example document.");

    const HeadingResult result = detect_headings(lines, {}, {});
    const std::vector<std::string> expected = {"8.1 Support routines", "8.1.1 __arm_sme_state",
                                               "8.1.2 64-bit mode"};
    CHECK(titles(result.headings) == expected);
}

TEST(a_block_of_large_text_is_not_a_heading) {
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, float size = 10, bool bold = false) {
        lines.push_back(make_line(0, std::move(text), y, size, bold));
        y += size > 10 ? 18 : 30;
    };
    add("1 Introduction", 14, true);
    add("Body text of the introduction, long enough to count.");
    add("A second line of body text keeps ten point the most common size.");
    add("A third line of body text, for the same reason as the second one.");
    // A quotation set as large as a heading, four lines long.
    add("The noise source state shall be protected from", 14, true);
    add("adversarial knowledge or influence to the greatest", 14, true);
    add("extent possible, and the methods used for this", 14, true);
    add("shall be documented in detail", 14, true);
    add("Body text that follows the quotation in the text font.");
    add("2 Supply", 14, true);
    add("Body text of the second chapter of the example.");
    add("3 Limits", 14, true);
    add("Body text of the third chapter of the example.");

    const HeadingResult result = detect_headings(lines, {}, {});
    CHECK(result.body_size == 10.0f);
    const std::vector<std::string> expected = {"1 Introduction", "2 Supply", "3 Limits"};
    CHECK(titles(result.headings) == expected);
}

TEST(text_headings_are_added_below_the_bookmark_level) {
    std::vector<Line> lines;
    float y = 100;
    const auto add = [&](std::string text, float size = 10, bool bold = false) {
        lines.push_back(make_line(0, std::move(text), y, size, bold));
        y += 20;
    };
    const auto add_body = [&] { add("Body text under the heading above, in the ordinary size."); };
    add("2 Supply", 16, true);          add_body();
    add("2.1 Limits", 13, true);        add_body();
    add("2.2 Contactor", 13, true);     add_body();
    // Numbered like headings and bold, but the numbers do not belong to chapter 2.
    add("7.1 Legacy item one", 13, true);    add_body();
    add("7.2 Legacy item two", 13, true);    add_body();
    add("7.3 Legacy item three", 13, true);  add_body();
    add("7.4 Legacy item four", 13, true);   add_body();
    add("3 Faults", 16, true);          add_body();
    add("3.1 Reset", 13, true);         add_body();
    add("4 Service", 16, true);         add_body();

    // The bookmarks only know the chapters.
    const std::vector<OutlineEntry> outline = {{"2 Supply", 1, 0, {}, {}},
                                               {"3 Faults", 1, 0, {}, {}},
                                               {"4 Service", 1, 0, {}, {}}};
    const std::vector<Affine> transforms(1);

    const HeadingResult result = detect_headings(lines, outline, transforms);
    CHECK(result.source == HeadingSource::Bookmark);
    CHECK_EQ(result.text_added, std::size_t{3});
    const std::vector<std::string> expected = {"2 Supply", "2.1 Limits", "2.2 Contactor",
                                               "3 Faults", "3.1 Reset",  "4 Service"};
    REQUIRE(titles(result.headings) == expected);
    CHECK(result.headings[0].source == HeadingSource::Bookmark);
    CHECK(result.headings[1].source == HeadingSource::Numbering);
    CHECK_EQ(result.headings[1].level, 2);

    HeadingOptions bookmarks_only;
    bookmarks_only.mode = HeadingMode::Bookmarks;
    CHECK_EQ(detect_headings(lines, outline, transforms, bookmarks_only).headings.size(), std::size_t{3});
}

TEST(a_bookmark_matches_the_heading_not_the_same_words_elsewhere) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "8 Support routines", 100, 24));
    lines.push_back(make_line(0, "8.1.1 __arm_sme_state", 130));           // small contents list of the chapter
    lines.push_back(make_line(0, "__arm_sme_state", 160, 13, true));        // the term alone, set large
    lines.push_back(make_line(0, "Provides a safe way of detecting the state.", 174));
    lines.push_back(make_line(0, "8.1.1 __arm_sme_state", 220, 12.5f));     // the heading itself
    lines.push_back(make_line(0, "Body text under the heading.", 240));
    lines.push_back(make_line(0, "9 Notes", 300, 24));

    const std::vector<OutlineEntry> outline = {{"8 Support routines", 1, 0, {}, {}},
                                               {"8.1.1 __arm_sme_state", 2, 0, {}, {}},
                                               {"9 Notes", 1, 0, {}, {}}};
    const std::vector<Affine> transforms(1);
    HeadingOptions bookmarks_only;
    bookmarks_only.mode = HeadingMode::Bookmarks;
    const HeadingResult result = detect_headings(lines, outline, transforms, bookmarks_only);
    REQUIRE(result.headings.size() == 3);
    CHECK_EQ(result.bookmarks_located, std::size_t{3});
    CHECK_EQ(result.headings[1].line_index, std::size_t{4});
}

TEST(a_bookmark_is_placed_at_its_heading_not_at_the_running_header) {
    // A datasheet: the running header "Ratings" (9 points, at the top of the
    // page, read last) says what the bookmark says; the heading "1 Ratings"
    // in 17 points is the place. Titles that start like a keyword ("Part
    // identification") or with a letter and a digit ("I2C switching") match
    // their numbered heading; a bookmark that points at the end of a page
    // finds its heading at the top of the next one.
    std::vector<Line> lines;
    lines.push_back(make_line(0, "1 Ratings", 119, 17, true));
    lines.push_back(make_line(0, "1.1 Thermal handling ratings", 165, 16, true));
    lines.push_back(make_line(0, "Body text of the ratings.", 200, 9));
    lines.push_back(make_line(0, "7 Part identification", 263, 17, true));
    lines.push_back(make_line(0, "3.6.1 I2C switching specifications", 676, 15, true));
    lines.push_back(make_line(0, "Ratings", 49.5f, 9, true));
    lines.push_back(make_line(0, "Part identification", 60, 9, true));
    lines.push_back(make_line(1, "6.1 Determining valid orderable parts", 85, 16, true));
    lines.push_back(make_line(1, "Body text of the next page.", 120, 9));

    std::vector<OutlineEntry> outline;
    outline.push_back({"Ratings", 1, 0, {}, {}});
    outline.push_back({"Thermal handling ratings", 2, 0, {}, {}});
    outline.push_back({"Part identification", 1, 0, {}, {}});
    outline.push_back({"I2C switching specifications", 2, 0, {}, {}});
    outline.push_back({"Determining valid orderable parts", 2, 0, {}, {}});
    const std::vector<Affine> transforms(2);

    const HeadingResult result = detect_headings(lines, outline, transforms, HeadingOptions{HeadingMode::Bookmarks});
    CHECK_EQ(result.bookmarks_located, std::size_t{5});
    const std::vector<std::string> expected = {"1 Ratings", "1.1 Thermal handling ratings", "7 Part identification",
                                               "3.6.1 I2C switching specifications",
                                               "6.1 Determining valid orderable parts"};
    CHECK(titles(result.headings) == expected);
    REQUIRE(result.headings.size() == 5);
    CHECK_EQ(result.headings[0].line_index, std::size_t{0});
    CHECK_EQ(result.headings[4].page, 1);
}

TEST(headings_from_bookmarks_are_located_in_the_text) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Cover page text", 100));
    lines.push_back(make_line(1, "1 Introduction", 100, 16, true));
    lines.push_back(make_line(1, "Body of the introduction.", 130));
    lines.push_back(make_line(1, "1.1 Scope and", 200, 13, true));
    lines.push_back(make_line(1, "purpose", 216, 13, true));
    lines.push_back(make_line(1, "Body of the scope.", 240));
    lines.push_back(make_line(2, "Figure only page caption", 500));

    std::vector<OutlineEntry> outline;
    outline.push_back({"Introduction", 1, 1, {}, {}});          // bookmark without the number
    outline.push_back({"1.1 Scope and purpose", 2, 1, {}, {}}); // title wrapped over two lines
    outline.push_back({"2 Block diagram", 1, 2, {}, {}});       // not in the page text
    const std::vector<Affine> transforms(3);

    const HeadingResult result = detect_headings(lines, outline, transforms);
    CHECK(result.source == HeadingSource::Bookmark);
    CHECK_EQ(result.bookmarks_total, std::size_t{3});
    CHECK_EQ(result.bookmarks_located, std::size_t{2});
    REQUIRE(result.headings.size() == 3);
    CHECK_EQ(result.headings[0].title, std::string("1 Introduction"));
    CHECK_EQ(result.headings[0].line_index, std::size_t{1});
    CHECK_EQ(result.headings[0].number, std::string("1"));
    CHECK_EQ(result.headings[1].title, std::string("1.1 Scope and purpose"));
    CHECK_EQ(result.headings[1].line_count, std::size_t{2});
    CHECK_EQ(result.headings[2].title, std::string("2 Block diagram"));
    CHECK_EQ(result.headings[2].line_count, std::size_t{0});
    CHECK_EQ(result.headings[2].line_index, std::size_t{6});
}

TEST(a_bookmark_with_codes_of_html_finds_its_heading) {
    // Some publishers leave the codes of their web page in the bookmarks. The page shows the letters.
    std::vector<Line> lines;
    const auto section = [&](const char* title) {
        const float y = 100 + 60 * static_cast<float>(lines.size() / 2);
        lines.push_back(make_line(0, title, y, 14, true));
        lines.push_back(make_line(0, "Text of this section.", y + 20));
    };
    section("1 THE ROLE OF γδ T CELLS");
    section("2 Growth of Δ-cells – a review");
    section("3 Effects on β2 receptors");
    section("4 How to write &gamma; on a web page");
    std::vector<OutlineEntry> outline;
    outline.push_back({"1 The Role of &gamma;&delta; T Cells", 1, 0, {}, {}});
    outline.push_back({"2 Growth of &Delta;&hyphen;cells &ndash; a review", 1, 0, {}, {}});
    outline.push_back({"3 Effects on &#946;2&#x20;receptors", 1, 0, {}, {}});
    outline.push_back({"4 How to write &gamma; on a web page", 1, 0, {}, {}});
    outline.push_back({"5 Not on the page: &gamma; &unknown;", 1, 0, {}, {}});
    const HeadingResult result = detect_headings(lines, outline, std::vector<Affine>(1));
    CHECK_EQ(result.bookmarks_located, std::size_t{4});
    REQUIRE(result.headings.size() == 5);
    CHECK(titles(result.headings) == (std::vector<std::string>{"1 THE ROLE OF γδ T CELLS", "2 Growth of Δ-cells – a review",
                                                               "3 Effects on β2 receptors", "4 How to write &gamma; on a web page",
                                                               "5 Not on the page: &gamma; &unknown;"}));
}

TEST(a_bookmark_finds_a_title_that_wraps_over_many_lines) {
    std::vector<Line> lines;
    const char* rows[] = {"4 Comparison of the", "mode of action of", "these cells in different", "locations in mice", "and humans"};
    for (int k = 0; k < 5; ++k) lines.push_back(make_line(0, rows[k], 100 + 16.0f * static_cast<float>(k), 13, true));
    for (int k = 0; k < 12; ++k) lines.push_back(make_line(0, "A line of the text of this section, in the size of the body.", 190 + 14.0f * static_cast<float>(k)));
    const std::string title = "4 Comparison of the mode of action of these cells in different locations in mice and humans";
    const HeadingResult result = detect_headings(lines, std::vector<OutlineEntry>(1, {title, 1, 0, {}, {}}), std::vector<Affine>(1),
                                                 {.mode = HeadingMode::Bookmarks});
    REQUIRE(result.bookmarks_located == 1);
    CHECK_EQ(result.headings[0].line_count, std::size_t{5});
    CHECK_EQ(result.headings[0].title, title);
    // The same words in small print are the citation of the article ("(2024) Comparison of ..."), not its title.
    for (int k = 0; k < 5; ++k) lines[static_cast<std::size_t>(k)].size = 7;
    CHECK_EQ(detect_headings(lines, std::vector<OutlineEntry>(1, {title, 1, 0, {}, {}}), std::vector<Affine>(1),
                             {.mode = HeadingMode::Bookmarks}).bookmarks_located, std::size_t{0});
}

TEST(a_title_with_codes_of_html_is_taken_from_the_page) {
    BundleInfo info;
    info.source_file = "article.pdf";
    info.meta.title = "Mouse and Human &gamma;&delta; T Cells";
    CHECK_EQ(document_title(info), std::string("Mouse and Human &gamma;&delta; T Cells"));   // nothing on the page says better
    info.printed_title = "Mouse and Human γδ T Cells";
    CHECK_EQ(document_title(info), std::string("Mouse and Human γδ T Cells"));
    info.printed_title = "Review";
    CHECK_EQ(document_title(info), std::string("Mouse and Human &gamma;&delta; T Cells"));
}

TEST(a_bookmark_that_is_not_in_the_text_is_placed_by_its_position) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "1 Overview", 100, 16, true));
    lines.push_back(make_line(0, "Text above the figure.", 130));
    lines.push_back(make_line(0, "Text below the figure, which belongs to the figure.", 400));
    lines.push_back(make_line(0, "2 Details", 500, 16, true));
    lines.push_back(make_line(0, "Text of the details.", 530));

    // The second bookmark points at the title of a figure, which is a picture: y = 300 on the page.
    std::vector<OutlineEntry> outline;
    outline.push_back({"1 Overview", 1, 0, {}, {}});
    outline.push_back({"Block diagram", 2, 0, 72.0f, 300.0f});
    outline.push_back({"2 Details", 1, 0, {}, {}});
    const std::vector<Affine> transforms(1);   // identity: the same coordinates on both sides
    HeadingOptions bookmarks_only;
    bookmarks_only.mode = HeadingMode::Bookmarks;

    const HeadingResult result = detect_headings(lines, outline, transforms, bookmarks_only);
    REQUIRE(result.headings.size() == 3);
    CHECK_EQ(result.bookmarks_located, std::size_t{2});
    CHECK_EQ(result.headings[1].title, std::string("Block diagram"));
    CHECK_EQ(result.headings[1].line_count, std::size_t{0});
    CHECK_EQ(result.headings[1].line_index, std::size_t{2});   // the first line below y = 300

    const std::vector<Section> sections = build_sections(lines, result.headings);
    REQUIRE(sections.size() == 3);
    REQUIRE(sections[1].paragraphs.size() == 1);
    CHECK_EQ(sections[1].paragraphs[0].text, std::string("Text below the figure, which belongs to the figure."));
}

TEST(a_bookmark_of_a_figure_or_a_table_starts_no_section) {
    // The text after a figure goes on with the section the figure stands in.
    const auto run = [](std::vector<std::string> marked, HeadingMode mode) {
        std::vector<Line> lines = {make_line(0, "Fig. 9 Overview", 100), make_line(1, "-", 80)};   // first a list of the figures
        std::vector<OutlineEntry> outline;
        float y = 100;
        for (const std::string& title : marked) {
            if (title.starts_with("Fig. 7")) {
                lines.push_back(make_line(1, "Fig. 7 | Flow of work. Each box is a step.", y));
            } else if (title.starts_with("TABLE 2")) {   // over two lines
                lines.push_back(make_line(1, title.substr(0, 20), y - 12, 12, true));
                lines.push_back(make_line(1, title.substr(21), y, 12, true));
            } else if (!title.starts_with("Fig. 9")) {   // that one is a picture
                lines.push_back(make_line(1, title, y, 12, true));
            }
            lines.push_back(make_line(1, "Text of the section, which goes on here.", y + 20));
            outline.push_back({title, 1, 1, {}, {}});
            y += 60;
        }
        HeadingOptions options;
        options.mode = mode;
        const HeadingResult result = detect_headings(lines, outline, std::vector<Affine>(2), options);
        return std::pair{titles(result.headings), result.captions};
    };
    using Titles = std::vector<std::string>;
    const Titles article = {"Methods", "Figure 1 Map of the area.", "Results", "TABLE 2: Values with their limits", "Discussion", "Summary"};
    CHECK(run(article, HeadingMode::Auto) == (std::pair{Titles{"Methods", "Results", "Discussion", "Summary"}, std::size_t{2}}));
    CHECK(run(article, HeadingMode::Bookmarks) == (std::pair{article, std::size_t{0}}));   // asked for: every bookmark
    CHECK(run({"Table", "Table 1 People", "Results", "Sources"}, HeadingMode::Auto) ==
          (std::pair{Titles{"Table", "Results", "Sources"}, std::size_t{1}}));
    // In a document that is a list of tables, the captions are its structure.
    const Titles tables = {"Notes", "Table 1 People", "Table 2 Homes", "Sources"};
    CHECK(run(tables, HeadingMode::Auto) == (std::pair{tables, std::size_t{0}}));
    // The line in the text goes on behind the title that the bookmark gives, or holds only its beginning.
    for (const char* title : {"Fig. 7 Flow of work", "Fig. 7 Flow of work. Each box is a step. Arrows show the way"}) {
        CHECK(run({"Methods", title, "Results", "Discussion"}, HeadingMode::Auto) ==
              (std::pair{Titles{"Methods", "Results", "Discussion"}, std::size_t{1}}));
    }
    // A caption that is not in the text would be lost.
    const Titles picture = {"Methods", "Fig. 9 Overview", "Results", "Discussion"};
    CHECK(run(picture, HeadingMode::Auto) == (std::pair{picture, std::size_t{0}}));
}

TEST(two_bookmarks_never_share_one_line) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Overview", 100, 16, true));
    lines.push_back(make_line(0, "Text of the overview.", 130));
    lines.push_back(make_line(0, "Details", 200, 16, true));
    lines.push_back(make_line(0, "Text of the details.", 230));
    const std::vector<OutlineEntry> outline = {{"Overview", 1, 0, {}, {}},
                                               {"Overview", 1, 0, {}, {}},   // the same title again
                                               {"Details", 1, 0, {}, {}}};
    const std::vector<Affine> transforms(1);
    const HeadingResult result = detect_headings(lines, outline, transforms);
    REQUIRE(result.headings.size() == 3);
    CHECK_EQ(result.bookmarks_located, std::size_t{2});
    CHECK_EQ(result.headings[0].line_count, std::size_t{1});
    CHECK_EQ(result.headings[1].line_count, std::size_t{0});   // not in the text a second time
}

TEST(a_pdf_with_only_one_or_two_bookmarks_is_read_by_its_text) {
    std::vector<Line> lines;
    float y = 100;
    for (const char* heading : {"1 Scope", "2 Supply", "3 Limits"}) {
        lines.push_back(make_line(0, heading, y, 16, true));
        lines.push_back(make_line(0, "Body text of this chapter, long enough to count as text.", y + 24));
        y += 60;
    }
    const std::vector<OutlineEntry> outline = {{"Cover", 1, 0, {}, {}}, {"1 Scope", 1, 0, {}, {}}};
    const std::vector<Affine> transforms(1);
    const HeadingResult result = detect_headings(lines, outline, transforms);
    CHECK(result.source == HeadingSource::Numbering);
    CHECK_EQ(result.headings.size(), std::size_t{3});
}

// ---- sections ---------------------------------------------------------------

TEST(paragraphs_follow_spacing_pages_and_lists) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "First paragraph, line one", 100));
    lines.push_back(make_line(0, "and line two.", 113));
    lines.push_back(make_line(0, "Second paragraph that runs over", 133));
    lines.push_back(make_line(1, "the page break.", 90));
    lines.push_back(make_line(1, "\xE2\x80\xA2 a bullet", 103));
    lines.push_back(make_line(1, "(1) a numbered item", 116));
    lines.push_back(make_line(1, "An inter-", 140));            // after a gap: new paragraph
    lines.push_back(make_line(1, "rupt and RS-", 153));
    lines.push_back(make_line(1, "485 stay intact.", 166));

    const auto paragraphs = build_paragraphs(lines, 1.3f);
    REQUIRE(paragraphs.size() == 5);
    CHECK_EQ(paragraphs[0].text, std::string("First paragraph, line one and line two."));
    CHECK_EQ(paragraphs[1].text, std::string("Second paragraph that runs over the page break."));
    CHECK_EQ(paragraphs[1].page, 0);
    CHECK_EQ(paragraphs[2].text, std::string("\xE2\x80\xA2 a bullet"));
    // Terms broken at a hyphen are joined without a space; no character is dropped.
    CHECK_EQ(paragraphs[4].text, std::string("An inter-rupt and RS-485 stay intact."));

    SectionOptions joined;
    joined.dehyphenate = true;
    const auto dehyphenated = build_paragraphs(lines, 1.3f, joined);
    REQUIRE(dehyphenated.size() == 5);
    CHECK_EQ(dehyphenated[4].text, std::string("An interrupt and RS-485 stay intact."));
}

TEST(paragraphs_begin_where_the_first_line_is_set_in) {
    // No space between the paragraphs: only the first line of each stands further right (most journals, many books).
    const auto page = [](std::initializer_list<std::pair<const char*, float>> text) {
        std::vector<Line> lines;
        for (const auto& [words, x0] : text) {
            lines.push_back(make_line(0, words, 100.0f + 13.0f * static_cast<float>(lines.size()), 10, false, x0));
        }
        return lines;
    };
    const auto paragraphs = build_paragraphs(page({{"The first paragraph begins at the edge", 72},
                                                   {"and ends here.", 72},
                                                   {"The second one is set in and has a", 84},
                                                   {"full stop. It ends with a note.12,13", 72},
                                                   {"A paragraph of one line.", 84},
                                                   {"The last one follows it (as the", 84},
                                                   {"others do).", 72}}),
                                             1.3f);
    REQUIRE(paragraphs.size() == 4);
    CHECK_EQ(paragraphs[0].text, std::string("The first paragraph begins at the edge and ends here."));
    CHECK_EQ(paragraphs[1].text, std::string("The second one is set in and has a full stop. It ends with a note.12,13"));
    CHECK_EQ(paragraphs[2].text, std::string("A paragraph of one line."));
    CHECK_EQ(paragraphs[3].text, std::string("The last one follows it (as the others do)."));

    // The lines of a list are set in for another reason. They do not hide the paragraphs, and an item stays whole.
    const auto list = build_paragraphs(page({{"The first paragraph ends here. 7", 72},
                                             {"The second one is set in and goes", 84},
                                             {"on for two lines.", 72},
                                             {"1. An item.", 72},
                                             {"It has a second line.", 84},
                                             {"2. An item that goes on in", 72},
                                             {"the second line", 84},
                                             {"3. An item that goes on in", 72},
                                             {"the second line.", 84}}),
                                       1.3f);
    REQUIRE(list.size() == 5);
    CHECK_EQ(list[1].text, std::string("The second one is set in and goes on for two lines."));
    CHECK_EQ(list[2].text, std::string("1. An item. It has a second line."));

    // A set-in line in the middle of a sentence is no paragraph there either.
    const auto formula = build_paragraphs(page({{"The first paragraph ends here.", 72},
                                                {"The second one is set in", 84},
                                                {"and holds a sum: it is", 72},
                                                {"s = a + b", 84},
                                                {"where a is a number.", 72},
                                                {"The third one is set in", 84},
                                                {"as well.", 72}}),
                                          1.3f);
    REQUIRE(formula.size() == 3);
    CHECK_EQ(formula[1].text, std::string("The second one is set in and holds a sum: it is s = a + b where a is a number."));

    // Not certain, so the text stays in one piece: the sentence goes on; what follows a colon; entries whose later
    // lines are set in; a line that is hardly set in, or far away.
    CHECK_EQ(build_paragraphs(page({{"The text goes round a", 72}, {"small picture at the", 84}, {"left.", 72}}), 1.3f).size(), std::size_t{1});
    CHECK_EQ(build_paragraphs(page({{"The sum is defined as:", 72}, {"s = a + b", 84}, {"where a is a number.", 72}}), 1.3f).size(), std::size_t{1});
    CHECK_EQ(build_paragraphs(page({{"Adams B. On pumps. Oxford.", 72}, {"2010.", 84}, {"Brown C. On valves. Berlin.", 72}, {"2011.", 84}}), 1.3f).size(),
             std::size_t{1});
    CHECK_EQ(build_paragraphs(page({{"Adams B. On pumps. 2010.", 72}, {"https://doi.org/10.1/a", 84}, {"Brown C. On valves. 2011.", 72},
                                    {"https://doi.org/10.1/b", 84}}), 1.3f).size(), std::size_t{1});
    CHECK_EQ(build_paragraphs(page({{"The newest one is", 72}, {"version 3.14", 72}, {"beside a small", 84}, {"picture.", 72}}), 1.3f).size(),
             std::size_t{1});
    CHECK_EQ(build_paragraphs(page({{"Adams B. On pumps. Oxford.", 72}, {"Reprint 2010", 84}, {"Brown C. A long title about", 72}, {"valves. 2011.", 84},
                                    {"Clark D. A long title about", 72}, {"gears. 2012.", 84}}), 1.3f).size(), std::size_t{1});
    CHECK_EQ(build_paragraphs(page({{"Bit 4 SRST: Software Reset.", 72}, {"Clears the queue.", 84}}), 1.3f).size(), std::size_t{1});
    CHECK_EQ(build_paragraphs(page({{"One line. And", 72}, {"one more.", 72}, {"Hardly set in, and", 75}, {"it goes on.", 72}}), 1.3f).size(), std::size_t{1});
    CHECK_EQ(build_paragraphs(page({{"One line. And", 72}, {"one more.", 72}, {"Set in the middle", 172}, {"it goes on.", 72}}), 1.3f).size(), std::size_t{1});
}

namespace {

WholeWords whole_words(std::initializer_list<const char*> lines) {
    WholeWords words;
    for (const char* line : lines) words.add(line);
    return words;
}

}  // namespace

TEST(a_word_broken_at_a_line_end_is_known_when_it_stands_whole_elsewhere) {
    const WholeWords words = whole_words({"Every interrupt has a number. The inter-", "rupt controller reads it."});
    CHECK(words.is_broken("The inter-", "rupt controller"));
    CHECK(words.is_broken("Inter-", "rupt"));                // at the start of a sentence
    CHECK(words.is_broken("a non-inter-", "rupt-driven loop"));
    CHECK(!words.is_broken("The soft-", "ware reads it"));   // "software" stands nowhere: not certain
    CHECK(!words.is_broken("All inter-", "rupts"));          // nor does "interrupts"
    CHECK(!words.is_broken("The inter", "rupt"));            // no hyphen
    CHECK(!words.is_broken("The inter -", "rupt"));
    CHECK(!words.is_broken("The inter-", "\"rupt\""));
    CHECK(!words.is_broken("-", "interrupt"));
    CHECK(!words.is_broken("", ""));
}

TEST(a_hyphen_that_the_document_writes_inside_a_line_stays) {
    // Both forms are in use: the end of the line does not tell which of them was broken.
    CHECK(whole_words({"wellbeing of the staff"}).is_broken("their well-", "being"));
    CHECK(!whole_words({"wellbeing of the staff", "a well-being programme"}).is_broken("their well-", "being"));
    // Names in capitals and numbers keep theirs: "RS-" / "485", "GPIO-" / "Port".
    const WholeWords names = whole_words({"RS485, GPIOPort, x86"});
    CHECK(!names.is_broken("RS-", "485"));
    CHECK(!names.is_broken("GPIO-", "Port"));
}

TEST(half_a_word_does_not_count_as_a_whole_word) {
    // "reform" stands here only at the end of a line, as the first half of "reformulate" - "re-form" is another word.
    CHECK(!whole_words({"they had to reform-", "ulate it"}).is_broken("the crystals re-", "form at night"));
    CHECK(whole_words({"the reform-based plan"}).is_broken("the re-", "form"));   // a whole word, inside a line
}

TEST(a_word_with_letters_beyond_ascii_is_joined_as_well) {
    const WholeWords words = whole_words({"Die L\xC3\xB6sung ist \xE2\x80\x9Enat\xC3\xBCrlich\xE2\x80\x9C."});
    CHECK(words.is_broken("die L\xC3\xB6-", "sung"));
    CHECK(words.is_broken("nat\xC3\xBC-", "rlich"));   // the quotation marks are no part of the word
    CHECK(!words.is_broken("die Be-", "sung"));
}

TEST(paragraphs_join_a_word_that_is_only_broken_at_the_end_of_a_line) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "The inter-", 100));
    lines.push_back(make_line(0, "rupt and the soft-", 113));
    lines.push_back(make_line(0, "ware: one interrupt each.", 126));
    WholeWords words;
    for (const Line& l : lines) words.add(l.text);
    SectionOptions options;
    options.words = &words;
    auto paragraphs = build_paragraphs(lines, 1.3f, options);
    REQUIRE(paragraphs.size() == 1);
    CHECK_EQ(paragraphs[0].text, std::string("The interrupt and the soft-ware: one interrupt each."));

    // Over a page break the word stays in two parts, each on its page, and the hyphen tells that it goes on.
    lines[1].page = lines[2].page = 1;
    lines[1].baseline = 90;
    lines[2].baseline = 103;
    paragraphs = build_paragraphs(lines, 1.3f, options);
    REQUIRE(paragraphs.size() == 1);
    CHECK_EQ(paragraphs[0].text, std::string("The inter-rupt and the soft-ware: one interrupt each."));
    CHECK(paragraphs[0].page_starts == (std::vector<std::pair<std::size_t, int>>{{10, 1}}));
}

TEST(a_change_of_font_size_starts_a_new_paragraph) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "A note in small print that", 100, 8));
    lines.push_back(make_line(0, "runs over two lines", 110, 8));
    lines.push_back(make_line(0, "Body text in the normal size", 122));      // close below, but larger
    lines.push_back(make_line(0, "which also runs over two lines.", 135));
    const auto paragraphs = build_paragraphs(lines, 1.3f);
    REQUIRE(paragraphs.size() == 2);
    CHECK_EQ(paragraphs[0].text, std::string("A note in small print that runs over two lines"));
    CHECK_EQ(paragraphs[1].text, std::string("Body text in the normal size which also runs over two lines."));
}

TEST(line_spacing_is_measured_before_paragraphs_are_cut) {
    // Double-spaced text: 24 pt from line to line at 10 pt, 48 pt between paragraphs.
    std::vector<Line> lines;
    float y = 100;
    for (int paragraph = 0; paragraph < 2; ++paragraph) {
        for (int i = 0; i < 5; ++i) {
            lines.push_back(make_line(0, "double spaced line " + std::to_string(i), y));
            y += 24;
        }
        y += 24;
    }
    CHECK(std::fabs(typical_line_pitch(lines) - 2.4f) < 0.01f);
    const std::vector<Section> sections = build_sections(lines, {});
    REQUIRE(sections.size() == 1);
    CHECK_EQ(sections[0].paragraphs.size(), std::size_t{2});
}

// Lines in font 1 are ordinary text, lines in font 2 are monospace, 6 pt per character.
SectionOptions monospace_options() {
    SectionOptions options;
    options.fonts = {FontFacts{}, FontFacts{false, 0.5f}, FontFacts{true, 0.6f}};
    return options;
}

Line text_line(int page, std::string text, float baseline) {
    Line line = make_line(page, std::move(text), baseline);
    line.font = 1;
    return line;
}

Line code_line(int page, std::string text, float baseline, float x0 = 72) {
    Line line = make_line(page, std::move(text), baseline, 10, false, x0);
    line.font = 2;
    return line;
}

TEST(monospace_lines_become_a_code_block) {
    std::vector<Line> lines;
    lines.push_back(text_line(0, "The loop is shown below.", 100));
    lines.push_back(code_line(0, "while (running) {", 120));
    lines.push_back(code_line(0, "step(); // one step", 132, 72 + 4 * 6));   // four characters further right
    // On the page three blanks stand before the comment: from ';' to '/' the pen moves four columns.
    lines.back().space_spans = {4 * 6.0f, 2 * 6.0f, 2 * 6.0f};
    lines.push_back(code_line(0, "}", 144));
    lines.push_back(code_line(0, "stop();", 168));                 // after an empty line
    lines.push_back(text_line(0, "The file is called", 200));
    lines.push_back(code_line(0, "charger.conf", 213));            // one monospace line inside a sentence
    lines.push_back(text_line(0, "and is read at start.", 226));

    const auto paragraphs = build_paragraphs(lines, 1.3f, monospace_options());
    REQUIRE(paragraphs.size() == 3);
    CHECK(paragraphs[1].kind == ParagraphKind::Code);
    CHECK_EQ(paragraphs[1].text, std::string("while (running) {\n    step();   // one step\n}\n\nstop();"));
    // A single monospace line is a term in the text, not a listing: the sentence stays whole.
    CHECK(paragraphs[2].kind == ParagraphKind::Text);
    CHECK_EQ(paragraphs[2].text, std::string("The file is called charger.conf and is read at start."));
}

TEST(a_code_block_ends_at_a_large_gap_a_new_column_or_a_new_page) {
    std::vector<Line> lines;
    lines.push_back(code_line(0, "first();", 100));
    lines.push_back(code_line(0, "second();", 112));
    lines.push_back(code_line(0, "third();", 200));            // far below: another listing
    lines.push_back(code_line(0, "fourth();", 212));
    lines.push_back(code_line(0, "right();", 100, 320));       // back up the page: the next column
    lines.push_back(code_line(0, "column();", 112, 320));
    lines.push_back(code_line(0, "alone();", 300, 320));       // far from the others: one line, no listing
    lines.push_back(code_line(1, "next();", 100));             // next page
    lines.push_back(code_line(1, "page();", 112));
    lines.push_back(code_line(2, "third();", 124));            // next page again, a little lower
    lines.push_back(code_line(2, "page();", 136));

    const auto paragraphs = build_paragraphs(lines, 1.3f, monospace_options());
    REQUIRE(paragraphs.size() == 6);
    CHECK_EQ(paragraphs[5].text, std::string("third();\npage();"));
    CHECK_EQ(paragraphs[5].page, 2);
    CHECK_EQ(paragraphs[0].text, std::string("first();\nsecond();"));
    CHECK_EQ(paragraphs[1].text, std::string("third();\nfourth();"));
    CHECK_EQ(paragraphs[2].text, std::string("right();\ncolumn();"));   // not indented by the column offset
    CHECK(paragraphs[2].kind == ParagraphKind::Code);
    CHECK_EQ(paragraphs[3].text, std::string("alone();"));
    CHECK(paragraphs[3].kind == ParagraphKind::Text);
    CHECK_EQ(paragraphs[4].text, std::string("next();\npage();"));
    CHECK_EQ(paragraphs[4].page, 1);
}

TEST(each_term_of_a_list_of_terms_is_a_paragraph) {
    // A short bold term, its description right below it, indented.
    std::vector<Line> lines;
    lines.push_back(make_line(0, "A few pins are used for internal functions, these are:", 494, 8, false, 71));
    lines.push_back(make_line(0, "GPIO29", 510, 8, true, 71));
    lines.push_back(make_line(0, "IP Used in ADC mode to measure VSYS/3", 522, 8, false, 87.6f));
    lines.push_back(make_line(0, "GPIO25", 534, 8, true, 71));
    lines.push_back(make_line(0, "OP Connected to user LED", 546, 8, false, 87.3f));
    lines.push_back(make_line(0, "Note that the pins are fixed.", 560, 8, false, 71));
    const auto paragraphs = build_paragraphs(lines, 1.5f);
    REQUIRE(paragraphs.size() == 4);
    CHECK_EQ(paragraphs[1].text, std::string("GPIO29 IP Used in ADC mode to measure VSYS/3"));
    CHECK_EQ(paragraphs[2].text, std::string("GPIO25 OP Connected to user LED"));
    CHECK_EQ(paragraphs[3].text, std::string("Note that the pins are fixed."));
}

TEST(table_rows_stay_on_their_own_lines) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Limits are listed below.", 100));
    Line header = make_line(0, "Parameter Min Max", 120);
    header.gaps = {9, 13};
    Line row = make_line(0, "Voltage 3.0 3.6", 133);
    row.gaps = {7, 11};
    lines.push_back(header);
    lines.push_back(row);
    lines.push_back(make_line(0, "Text after the table.", 160));

    const auto paragraphs = build_paragraphs(lines, 1.3f);
    REQUIRE(paragraphs.size() == 3);
    CHECK(paragraphs[1].kind == ParagraphKind::Rows);
    CHECK_EQ(paragraphs[1].text, std::string("Parameter | Min | Max\nVoltage | 3.0 | 3.6"));
}

// A table row with its cells at the given x positions (each character 5.5 pt wide).
Line row_line(std::initializer_list<std::pair<std::string_view, float>> cells, float baseline) {
    Line line;
    line.size = 10;
    line.baseline = baseline;
    line.y0 = baseline - 7;
    line.y1 = baseline + 2;
    for (const auto& [text, x] : cells) {
        if (line.text.empty()) {
            line.x0 = line.origin_x = x;
        } else {
            line.gaps.push_back(static_cast<std::uint32_t>(line.text.size()));
            line.gap_begin.push_back(line.x1);
            line.gap_end.push_back(x);
            line.text.push_back(' ');
        }
        line.text += text;
        line.x1 = x + 5.5f * static_cast<float>(text.size());
    }
    return line;
}

TEST(empty_table_cells_keep_their_place) {
    std::vector<Line> lines;
    lines.push_back(row_line({{"Parameter", 72}, {"Min", 250}, {"Typ", 320}, {"Max", 390}, {"Unit", 460}}, 100));
    lines.push_back(row_line({{"Logic supply voltage", 72}, {"3.0", 250}, {"3.3", 320}, {"3.6", 390}, {"V", 460}}, 113));
    lines.push_back(row_line({{"Output current", 72}, {"0", 250}, {"200", 390}, {"A", 460}}, 126));   // no typical value
    lines.push_back(row_line({{"Standby current", 72}, {"5", 320}, {"mA", 460}}, 139));               // only a typical value
    lines.push_back(row_line({{"1.5", 250}, {"2.5", 390}, {"W", 460}}, 152));                         // no name, no typical value

    const auto paragraphs = build_paragraphs(lines, 1.3f);
    REQUIRE(paragraphs.size() == 1);
    CHECK(paragraphs[0].kind == ParagraphKind::Rows);
    CHECK_EQ(paragraphs[0].text, std::string("Parameter | Min | Typ | Max | Unit\n"
                                             "Logic supply voltage | 3.0 | 3.3 | 3.6 | V\n"
                                             "Output current | 0 |  | 200 | A\n"
                                             "Standby current |  | 5 |  | mA\n"
                                             "| 1.5 |  | 2.5 | W"));
}

TEST(a_cell_that_wraps_stays_in_its_row) {
    std::vector<Line> lines;
    lines.push_back(row_line({{"Name", 72}, {"Mask", 250}, {"Comment", 320}}, 100));
    lines.push_back(row_line({{"VARIANT_PCS", 72}, {"0x80", 250}, {"The function may follow a", 320}}, 113));
    lines.push_back(row_line({{"variant procedure call standard.", 320}}, 126));   // rest of the comment
    lines.push_back(row_line({{"OTHER_FLAG", 72}, {"0x40", 250}, {"Short.", 320}}, 139));
    lines.push_back(make_line(0, "Text after the table.", 170));

    const auto paragraphs = build_paragraphs(lines, 1.3f);
    REQUIRE(paragraphs.size() == 2);
    CHECK(paragraphs[0].kind == ParagraphKind::Rows);
    CHECK_EQ(paragraphs[0].text, std::string("Name | Mask | Comment\n"
                                             "VARIANT_PCS | 0x80 | The function may follow a variant procedure call standard.\n"
                                             "OTHER_FLAG | 0x40 | Short."));
    CHECK(paragraphs[1].kind == ParagraphKind::Text);

    // The rest of a cell in a middle column, over two lines.
    std::vector<Line> middle;
    middle.push_back(row_line({{"Bit", 72}, {"Description", 150}, {"Reset", 400}}, 100));
    middle.push_back(row_line({{"0", 72}, {"Set when the module", 150}, {"0", 400}}, 113));
    middle.push_back(row_line({{"is ready to take a", 150}}, 126));
    middle.push_back(row_line({{"command.", 150}}, 139));
    const auto joined = build_paragraphs(middle, 1.3f);
    REQUIRE(joined.size() == 1);
    CHECK_EQ(joined[0].text, std::string("Bit | Description | Reset\n0 | Set when the module is ready to take a command. | 0"));

    // A line at the left margin right under a row is not the rest of a cell.
    std::vector<Line> margin = {lines[0], lines[1], make_line(0, "Note: masks may be combined.", 126)};
    const auto apart = build_paragraphs(margin, 1.3f);
    REQUIRE(apart.size() == 2);
    CHECK_EQ(apart[1].text, std::string("Note: masks may be combined."));

    // On the next page a line does not continue a cell of the page before.
    std::vector<Line> pages = {lines[0], lines[1], lines[2]};
    pages[2].page = 1;
    pages[2].baseline = 60;
    CHECK(build_paragraphs(pages, 1.3f).size() == 2);
}

TEST(a_table_stored_cell_by_cell_is_rebuilt_from_the_positions) {
    // A register field table as many PDFs store it: the name, then every line of
    // the description, then Access and Reset - which stand back up on the first line.
    std::vector<Line> lines;
    lines.push_back(row_line({{"Field", 72}, {"Description", 150}, {"Access", 400}, {"Reset", 460}}, 100));
    lines.push_back(row_line({{"haltreq", 72}, {"Writing 0 clears the", 150}}, 113));
    lines.push_back(row_line({{"halt request bit.", 150}}, 126));
    lines.push_back(row_line({{"WARZ", 400}, {"-", 460}}, 113));
    lines.push_back(row_line({{"resumereq", 72}, {"Writing 1 resumes", 150}}, 145));
    lines.push_back(row_line({{"the selected harts.", 150}}, 158));
    lines.push_back(row_line({{"W1", 400}, {"-", 460}}, 145));
    lines.push_back(make_line(0, "Text after the table runs across all of the columns of the page.", 185));

    const auto paragraphs = build_paragraphs(lines, 1.3f);
    REQUIRE(paragraphs.size() == 2);
    CHECK(paragraphs[0].kind == ParagraphKind::Rows);
    CHECK_EQ(paragraphs[0].text, std::string("Field | Description | Access | Reset\n"
                                             "haltreq | Writing 0 clears the halt request bit. | WARZ | -\n"
                                             "resumereq | Writing 1 resumes the selected harts. | W1 | -"));
    CHECK(paragraphs[1].kind == ParagraphKind::Text);

    // The table on the next page, right after another table that ends a page: rebuilt as well.
    std::vector<Line> after = {row_line({{"31", 72}, {"30", 150}, {"0", 460}}, 700)};
    for (const Line& l : lines) {
        after.push_back(l);
        after.back().page = 1;
    }
    const auto both = build_paragraphs(after, 1.3f);
    REQUIRE(both.size() == 3);
    CHECK_EQ(both[1].text, paragraphs[0].text);

    // The header prints "Access Reset" as one block, but the rows have two cells
    // there: the cells stay apart (a column the header did not show).
    std::vector<Line> merged = lines;
    merged[0] = row_line({{"Field", 72}, {"Description", 150}, {"Access Reset", 400}}, 100);
    const auto apart = build_paragraphs(merged, 1.3f);
    REQUIRE(apart.size() == 2);
    CHECK_EQ(apart[0].text, std::string("Field | Description | Access Reset |\n"
                                        "haltreq | Writing 0 clears the halt request bit. | WARZ | -\n"
                                        "resumereq | Writing 1 resumes the selected harts. | W1 | -"));

    // Text that crosses the columns ends the table; nothing after it is taken in.
    std::vector<Line> cut = {lines[0], lines[1], lines[2], lines[3], lines[7], lines[4], lines[6]};
    const auto parts = build_paragraphs(cut, 1.3f);
    REQUIRE(parts.size() >= 2);
    CHECK_EQ(parts[0].text, std::string("Field | Description | Access | Reset\n"
                                        "haltreq | Writing 0 clears the halt request bit. | WARZ | -"));
}

TEST(table_cells_join_a_word_that_is_only_broken_at_the_end_of_a_line) {
    const WholeWords words = whole_words({"an interrupt"});
    std::string cell = "Clears the inter-";
    join_cell_line(cell, "rupt and the soft-", false, &words);
    join_cell_line(cell, "ware flag", false, &words);
    CHECK_EQ(cell, std::string("Clears the interrupt and the soft-ware flag"));

    // A table drawn with lines.
    std::vector<Line> ruled = {placed_line(114, {{56, "Name"}, {136, "Meaning"}}),
                               placed_line(134, {{56, "IRQ"}, {136, "The"}, {160, "inter-"}}),
                               placed_line(148, {{136, "rupt"}, {165, "flag"}})};
    std::int32_t id = kLatticeTableId;
    LatticeOptions lattice;
    lattice.words = &words;
    CHECK_EQ(find_lattice_tables(ruled, grid_rules({50, 130, 230}, {100, 120, 160}), id, lattice).tables, std::size_t{1});
    CHECK(ruled[1].cells == (std::vector<std::string>{"IRQ", "The interrupt flag"}));

    // A table stored cell by cell.
    std::vector<Line> stored = {placed_line(100, {{72, "Name"}, {200, "Meaning"}, {330, "Reset"}}),
                                text_in(72, 112, "IRQ"),
                                placed_line(112, {{200, "The"}, {222, "inter-"}}),
                                placed_line(124, {{200, "rupt"}, {226, "flag"}}),
                                text_in(330, 112, "0"),
                                placed_line(136, {{72, "MUX"}, {200, "Pins"}, {330, "1"}}),
                                placed_line(148, {{72, "ODT"}, {200, "Pads"}, {330, "0"}})};
    CHECK_EQ(find_stored_tables(stored, id, &words), std::size_t{1});
    CHECK(stored[1].cells == (std::vector<std::string>{"IRQ", "The interrupt flag", "0"}));

    // Tables set by their text alone: the rest of a cell below its row, and the beginning of a cell above it.
    const std::vector<Line> wrapped = {row_line({{"Bit", 72}, {"Description", 150}, {"Reset", 400}}, 100),
                                       row_line({{"0", 72}, {"Set by the inter-", 150}, {"0", 400}}, 113),
                                       row_line({{"rupt controller.", 150}}, 126)};
    const std::vector<const Line*> rows = {&wrapped[0], &wrapped[1], &wrapped[2]};
    CHECK_EQ(rows_text(rows, std::vector<std::uint8_t>{0, 0, 1}, &words),
             std::string("Bit | Description | Reset\n0 | Set by the interrupt controller. | 0"));

    SectionOptions options;
    options.words = &words;
    std::vector<Line> stream = {placed_line(100, {{72, "Offset"}, {130, "Name"}, {230, "Mode"}, {300, "Access"}, {380, "Description"}}),
              placed_line(120, {{72, "0x000"}, {130, "Control"}, {230, "CTRL"}, {300, "RW"}, {380, "Enables"}, {421, "it"}}),
              placed_line(142, {{130, "Status"}, {380, "Clears"}, {416, "inter-"}}),
              placed_line(150, {{72, "0x018"}, {230, "CFCS"}, {300, "RW"}, {380, "rupt"}, {405, "and"}}),
              placed_line(158, {{130, "register"}, {380, "event"}, {410, "flags"}}),
              placed_line(180, {{72, "0x01C"}, {130, "Receive"}, {230, "RXD"}, {300, "RO"}, {380, "Reads"}, {414, "data"}})};
    for (Line& l : stream) l.table = true;
    stream[2].continues = 2;
    stream[4].continues = 1;
    auto paragraphs = build_paragraphs(stream, 1.2f, options);
    REQUIRE(paragraphs.size() == 1);
    CHECK(paragraphs[0].text.contains("\n0x018 | Status register | CFCS | RW | Clears interrupt and event flags\n"));

    // A table whose rows are put together from the positions.
    stream = {row_line({{"Field", 72}, {"Description", 150}, {"Access", 400}, {"Reset", 460}}, 100),
              row_line({{"haltreq", 72}, {"Writing 0 clears the inter-", 150}}, 113),
              row_line({{"rupt request bit.", 150}}, 126),
              row_line({{"WARZ", 400}, {"-", 460}}, 113),
              row_line({{"resumereq", 72}, {"Writing 1 resumes", 150}}, 145),
              row_line({{"the selected harts.", 150}}, 158),
              row_line({{"W1", 400}, {"-", 460}}, 145)};
    paragraphs = build_paragraphs(stream, 1.3f, options);
    REQUIRE(paragraphs.size() == 1);
    CHECK(paragraphs[0].text.contains("\nhaltreq | Writing 0 clears the interrupt request bit. | WARZ | -\n"));

    // The same under a header printed in pieces, with a paragraph right above it.
    stream = {make_line(0, "The inter-", 64),
              make_line(0, "rupt costs of the group by channel and by reference, all of them in thousands:", 77),
              make_line(0, "Revenue Channel", 93, 10, false, 58), make_line(0, "Ref", 93, 10, false, 150),
              make_line(0, "Gross", 88, 10, false, 248), make_line(0, "Revenue", 99, 10, false, 248),
              make_line(0, "Cost", 93, 10, false, 312), make_line(0, "Net", 93, 10, false, 430),
              row_line({{"Cloud SaaS", 58}, {"IFRS-A", 150}, {"$4,385.00", 248}}, 121.8f),
              row_line({{"per inter-", 312}}, 116.6f), row_line({{"rupt", 312}}, 127),
              row_line({{"$2,251.50", 430}}, 121.8f),
              row_line({{"Licensing", 58}, {"IFRS-B", 150}, {"$3,759.40", 248}}, 148.8f),
              row_line({{"none", 312}}, 148.8f), row_line({{"$1,930.45", 430}}, 148.8f)};
    paragraphs = build_paragraphs(stream, 1.3f, options);
    REQUIRE(paragraphs.size() == 2);
    CHECK_EQ(paragraphs[0].text,
             std::string("The interrupt costs of the group by channel and by reference, all of them in thousands:"));
    CHECK_EQ(paragraphs[1].text, std::string("Revenue Channel | Ref | Gross Revenue | Cost | Net\n"
                                             "Cloud SaaS | IFRS-A | $4,385.00 | per interrupt | $2,251.50\n"
                                             "Licensing | IFRS-B | $3,759.40 | none | $1,930.45"));
}

TEST(a_cell_set_tight_against_the_next_column_is_split_there) {
    // Raft roles: in the rows below the first, the third column follows the
    // second after a space of only 1.3 font sizes. The column starts in that
    // space: the row keeps its three cells.
    std::vector<Line> lines;
    lines.push_back(placed_line(74, {{60, "Role"}, {228, "Responsibilities"}, {382, "Transition"}, {442, "Trigger"}}));
    lines.push_back(placed_line(94.5f, {{60, "Leader"}, {228, "Handles"}, {271, "client"}, {308, "requests"}}));
    lines.push_back(placed_line(105.5f, {{228, "heartbeats"}}));
    lines.push_back(placed_line(94.5f, {{382, "Elected"}, {424, "by"}, {440, "majority"}}));
    lines.push_back(placed_line(126.5f, {{60, "Candidate"}, {228, "Requests"}, {274.5f, "votes"}, {304.5f, "term"},
                                         {329, "counter"}, {382, "Election"}, {430, "timeout"}}));
    lines.push_back(placed_line(147.5f, {{60, "Follower"}, {228, "Responds"}, {280, "to"}, {296, "RPCs"},
                                         {382, "Discovers"}, {436, "term"}}));
    const auto paragraphs = build_paragraphs(lines, 1.2f);
    REQUIRE(paragraphs.size() == 1);
    CHECK_EQ(paragraphs[0].text, std::string("Role | Responsibilities | Transition Trigger\n"
                                             "Leader | Handles client requests heartbeats | Elected by majority\n"
                                             "Candidate | Requests votes term counter | Election timeout\n"
                                             "Follower | Responds to RPCs | Discovers term"));
}

TEST(a_table_row_is_the_band_its_cells_share) {
    // A ledger: the cells of a row are set in the middle of the row. A code
    // that wraps stands half a line above and below the values; the header
    // prints "GAAP Code" and "Q1" as one block. Every cell stays in its row
    // and in its column.
    std::vector<Line> lines;
    lines.push_back(placed_line(165, {{58, "Line"}, {85, "Item"}, {198, "GAAP"}, {225, "Code"}, {262, "Q1"}, {340, "Q2"}}));
    lines.push_back(placed_line(200, {{58, "Cash"}, {85, "and"}, {106, "Cash"}}));
    lines.push_back(placed_line(193, {{198, "UG-101"}}));
    lines.push_back(placed_line(207, {{198, "(old)"}}));
    lines.push_back(placed_line(200, {{272, "$24,262.50"}, {340, "$55,766.70"}}));
    lines.push_back(placed_line(229, {{58, "Accounts"}, {106, "Receivable"}}));
    lines.push_back(placed_line(243, {{58, "(Net)"}}));
    lines.push_back(placed_line(229, {{198, "UG-103"}}));
    lines.push_back(placed_line(243, {{198, "(new)"}}));
    lines.push_back(placed_line(236, {{272, "$30,112.50"}, {340, "$24,732.80"}}));
    const auto paragraphs = build_paragraphs(lines, 1.4f);
    REQUIRE(paragraphs.size() == 1);
    CHECK_EQ(paragraphs[0].text, std::string("Line Item | GAAP Code | Q1 | Q2\n"
                                             "Cash and Cash | UG-101 (old) | $24,262.50 | $55,766.70\n"
                                             "Accounts Receivable (Net) | UG-103 (new) | $30,112.50 | $24,732.80"));
}

TEST(a_table_header_printed_in_pieces_above_the_rows_is_its_header) {
    // Each column heading on its own ("Gross" over "Revenue"), read before
    // the first row as a paragraph of text: it is the header of the table.
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Revenue Channel", 93, 10, false, 58));
    lines.push_back(make_line(0, "Ref", 93, 10, false, 150));
    lines.push_back(make_line(0, "Gross", 88, 10, false, 248));
    lines.push_back(make_line(0, "Revenue", 99, 10, false, 248));
    lines.push_back(make_line(0, "Cost", 93, 10, false, 312));
    lines.push_back(make_line(0, "Net", 93, 10, false, 430));
    lines.push_back(row_line({{"Cloud SaaS", 58}, {"IFRS-A", 150}, {"$4,385.00", 248}}, 121.8f));
    lines.push_back(row_line({{"($1,534.00", 312}}, 116.6f));
    lines.push_back(row_line({{")", 361}}, 127));
    lines.push_back(row_line({{"$2,251.50", 430}}, 121.8f));
    lines.push_back(row_line({{"Licensing", 58}, {"IFRS-B", 150}, {"$3,759.40", 248}}, 148.8f));
    lines.push_back(row_line({{"($1,315.79", 312}}, 143.6f));
    lines.push_back(row_line({{")", 361}}, 154));
    lines.push_back(row_line({{"$1,930.45", 430}}, 148.8f));
    const auto paragraphs = build_paragraphs(lines, 1.3f);
    REQUIRE(paragraphs.size() == 1);
    CHECK(paragraphs[0].kind == ParagraphKind::Rows);
    CHECK_EQ(paragraphs[0].text, std::string("Revenue Channel | Ref | Gross Revenue | Cost | Net\n"
                                             "Cloud SaaS | IFRS-A | $4,385.00 | ($1,534.00) | $2,251.50\n"
                                             "Licensing | IFRS-B | $3,759.40 | ($1,315.79) | $1,930.45"));

    // A caption above the rows runs across the columns: it stays text.
    std::vector<Line> captioned = {make_line(0, "Table 6. Segment income by channel and region of the group", 93),
                                   make_line(0, "Gross", 99, 10, false, 248)};
    captioned.insert(captioned.end(), lines.begin() + 6, lines.end());
    const auto apart = build_paragraphs(captioned, 1.3f);
    REQUIRE(!apart.empty());
    CHECK(apart[0].kind == ParagraphKind::Text);
}

TEST(stacked_values_belong_to_the_stacked_labels_beside_them) {
    // A datasheet: the labels of the conditions are set 12 points apart, the
    // values 18 points apart and lower. One value line for each label, in
    // order; the line above the labels is the title of the row.
    std::vector<Line> lines;
    lines.push_back(row_line({{"Symbol", 54}, {"Min.", 312}, {"Typ.", 358}, {"Max.", 407}, {"Unit", 458}}, 178));
    lines.push_back(row_line({{"IDD_STOP Stop mode current", 80}}, 202.2f));
    lines.push_back(row_line({{"\xE2\x80\xA2 25 C", 138}}, 214.4f));
    lines.push_back(row_line({{"\xE2\x80\xA2 -40 C", 138}}, 226.7f));
    lines.push_back(row_line({{"\xE2\x80\xA2 105 C", 138}}, 238.9f));
    lines.push_back(row_line({{"\xE2\x80\x94", 339}, {"406", 386}, {"730", 436}, {"uA", 487}}, 220.2f));
    lines.push_back(row_line({{"\xE2\x80\x94", 339}, {"386", 386}, {"700", 436}, {"uA", 487}}, 238.4f));
    lines.push_back(row_line({{"\xE2\x80\x94", 339}, {"792", 386}, {"898", 436}, {"uA", 487}}, 256.7f));
    const auto paragraphs = build_paragraphs(lines, 1.2f);
    REQUIRE(paragraphs.size() == 1);
    CHECK_EQ(paragraphs[0].text, std::string("Symbol | Min. | Typ. | Max. | Unit\n"
                                             "IDD_STOP Stop mode current |  |  |  |\n"
                                             "\xE2\x80\xA2 25 C | \xE2\x80\x94 | 406 | 730 | uA\n"
                                             "\xE2\x80\xA2 -40 C | \xE2\x80\x94 | 386 | 700 | uA\n"
                                             "\xE2\x80\xA2 105 C | \xE2\x80\x94 | 792 | 898 | uA"));
}

TEST(a_cell_set_in_the_middle_of_its_column_stays_in_it) {
    // "See note" starts left of its column heading "Max.", in the middle of
    // the column. A heading alone between the rows is no cell.
    std::vector<Line> lines;
    lines.push_back(row_line({{"Symbol", 54}, {"Description", 150}, {"Min.", 309}, {"Typ.", 358}, {"Max.", 407},
                              {"Unit", 458}}, 100));
    lines.push_back(row_line({{"IDDA", 62}, {"Analog", 150}, {"-", 312}, {"-", 362}, {"See note", 398}, {"mA", 459}}, 116));
    lines.push_back(row_line({{"IDD_RUN", 62}, {"Run mode", 150}, {"8.82", 358}, {"9.15", 407}, {"mA", 459}}, 132));
    lines.push_back(row_line({{"code executing", 150}}, 144));
    lines.push_back(make_line(0, "Other currents", 168, 10, false, 140));
    lines.push_back(row_line({{"IDD_WAIT", 62}, {"Wait mode", 150}, {"5.78", 358}, {"5.90", 407}, {"mA", 459}}, 192));
    const auto paragraphs = build_paragraphs(lines, 1.2f);
    REQUIRE(paragraphs.size() >= 2);
    CHECK_EQ(paragraphs[0].text, std::string("Symbol | Description | Min. | Typ. | Max. | Unit\n"
                                             "IDDA | Analog | - | - | See note | mA\n"
                                             "IDD_RUN | Run mode code executing |  | 8.82 | 9.15 | mA"));
    CHECK_EQ(paragraphs[1].text, std::string("Other currents"));
}

TEST(a_row_of_two_cells_under_one_header_cell_is_a_row) {
    // "VOL" and its description stand under one header block "Symbol
    // Description" and nowhere else: a row of its own, not the rest of the header.
    std::vector<Line> lines;
    lines.push_back(row_line({{"Symbol Description", 54}, {"Min.", 309}, {"Max.", 407}, {"Unit", 458}}, 100));
    lines.push_back(row_line({{"VOL", 92}, {"Output low voltage", 144}}, 118));
    lines.push_back(row_line({{"\xE2\x80\xA2 2.7 V", 144}, {"-", 312}, {"0.5", 407}, {"V", 459}}, 134.4f));
    lines.push_back(row_line({{"\xE2\x80\xA2 1.7 V", 144}, {"-", 312}, {"0.6", 407}, {"V", 459}}, 150.8f));
    const auto paragraphs = build_paragraphs(lines, 1.2f);
    REQUIRE(paragraphs.size() == 1);
    CHECK_EQ(paragraphs[0].text, std::string("Symbol Description |  | Min. | Max. | Unit\n"
                                             "VOL | Output low voltage |  |  |\n"
                                             "| \xE2\x80\xA2 2.7 V | - | 0.5 | V\n"
                                             "| \xE2\x80\xA2 1.7 V | - | 0.6 | V"));
}

TEST(a_cell_runs_across_a_column_found_in_the_rows) {
    // The header prints "Symbol Description" as one block; the rows show the
    // two columns. A symbol set close to its description is split from it.
    std::vector<Line> lines;
    lines.push_back(placed_line(101.9f, {{54, "Symbol"}, {99, "Description"}, {309, "Min."}, {358, "Typ."}}));
    lines.push_back(placed_line(118, {{57, "VLVDH"}, {96, "Falling"}, {140, "low"}, {309, "2.48"}, {358, "2.56"}}));
    lines.push_back(placed_line(129, {{96.5f, "range"}}));
    Line small = placed_line(146, {{57, "VLVW1H"}}, 7.6f);   // a symbol with a subscript: a smaller size
    lines.push_back(small);
    lines.push_back(placed_line(146.5f, {{99, "Level"}, {131, "1"}}));
    lines.push_back(placed_line(146.5f, {{309, "2.62"}, {358, "2.70"}}));
    lines.push_back(placed_line(170, {{61, "VBG"}, {99, "Bandgap"}, {144, "voltage"}, {309, "0.97"}, {358, "1.00"}}));
    const auto paragraphs = build_paragraphs(lines, 1.2f);
    REQUIRE(paragraphs.size() == 1);
    CHECK_EQ(paragraphs[0].text, std::string("Symbol | Description | Min. | Typ.\n"
                                             "VLVDH | Falling low range | 2.48 | 2.56\n"
                                             "VLVW1H | Level 1 | 2.62 | 2.70\n"
                                             "VBG | Bandgap voltage | 0.97 | 1.00"));
}

TEST(a_figure_ends_a_table_and_keeps_its_place) {
    std::vector<Line> lines;
    lines.push_back(row_line({{"Name", 72}, {"Mask", 250}, {"Comment", 320}}, 100));
    lines.push_back(row_line({{"VARIANT_PCS", 72}, {"0x80", 250}, {"The function may follow a", 320}}, 113));
    lines.push_back(row_line({{"variant procedure call standard.", 320}}, 126));
    Line figure;
    figure.figure = 1;
    figure.x0 = 72;
    figure.x1 = 400;
    figure.y0 = 130;
    figure.y1 = 200;
    figure.baseline = 200;
    lines.push_back(figure);
    lines.push_back(row_line({{"OTHER_FLAG", 72}, {"0x40", 250}, {"Short.", 320}}, 220));
    const auto paragraphs = build_paragraphs(lines, 1.3f);
    REQUIRE(paragraphs.size() == 3);
    CHECK(paragraphs[0].kind == ParagraphKind::Rows);
    CHECK(paragraphs[1].kind == ParagraphKind::Figure);
    CHECK_EQ(paragraphs[1].text, std::string("1"));
}

TEST(a_name_broken_in_a_narrow_cell_is_joined_without_a_space) {
    // Pin tables: a name too wide for its column goes on in the next line.
    // Only a break that is certainly inside one name loses the space.
    std::vector<Line> lines;
    lines.push_back(row_line({{"No", 72}, {"Pin", 110}, {"Default", 170}, {"Alt", 250}, {"Name", 330}, {"Cost", 430}}, 100));
    // the table is stored cell by cell: each piece is a line of its own
    for (const auto& [text, x, baseline] : std::initializer_list<std::tuple<const char*, float, float>>{
             {"2", 72, 113}, {"PTA1", 110, 113}, {"LCD_P2", 170, 113}, {"4", 180, 124}, {"UART2_", 250, 113},
             {"RX", 255, 124}, {"Register", 330, 113}, {"0", 335, 124}, {"($1,534.00", 430, 113}, {")", 480, 124},
             {"5", 72, 141}, {"PTA4/", 110, 141}, {"LLWU_P", 110, 152}, {"15", 115, 163}, {"SPI2_MI", 170, 141},
             {"SO", 180, 152}, {"field", 250, 141},
             {"_2", 255, 152}, {"Reset", 330, 141}, {"value", 335, 152}, {"$12.00", 430, 141}}) {
        lines.push_back(row_line({{text, x}}, baseline));
    }
    const auto paragraphs = build_paragraphs(lines, 1.2f);
    REQUIRE(paragraphs.size() == 1);
    CHECK_EQ(paragraphs[0].text, std::string("No | Pin | Default | Alt | Name | Cost\n"
                                             "2 | PTA1 | LCD_P24 | UART2_RX | Register 0 | ($1,534.00)\n"
                                             "5 | PTA4/LLWU_P15 | SPI2_MISO | field_2 | Reset value | $12.00"));
}

TEST(a_monospace_name_in_a_table_cell_stays_in_the_table) {
    // A register map: the acronym is set in a monospace font and wraps. Two
    // monospace lines one above the other are no listing inside a table row.
    SectionOptions options;
    options.fonts.resize(2);
    options.fonts[1].monospace = true;
    std::vector<Line> lines;
    lines.push_back(row_line({{"Offset", 58}, {"Register Name", 120}, {"Acronym", 218}, {"Access", 290}, {"Reset", 340}}, 89));
    Line name = row_line({{"0x0000", 58}, {"Config Register", 120}}, 105.5f);
    lines.push_back(name);
    lines.push_back(row_line({{"0", 125}}, 116));
    Line acronym = row_line({{"CAN_FD_REG_", 218}}, 105.5f);
    acronym.font = 1;
    lines.push_back(acronym);
    Line rest = row_line({{"0", 219}}, 116);
    rest.font = 1;
    lines.push_back(rest);
    lines.push_back(row_line({{"RO", 290}, {"0x00000000", 340}}, 105.5f));
    lines.push_back(row_line({{"0x0004", 58}, {"Status Register 1", 120}, {"CAN_FD_REG_1", 218}, {"R/W", 290},
                              {"0x00001A2B", 340}}, 132.5f));
    const auto paragraphs = build_paragraphs(lines, 1.3f, options);
    REQUIRE(paragraphs.size() == 1);
    CHECK_EQ(paragraphs[0].text, std::string("Offset | Register Name | Acronym | Access | Reset\n"
                                             "0x0000 | Config Register 0 | CAN_FD_REG_0 | RO | 0x00000000\n"
                                             "0x0004 | Status Register 1 | CAN_FD_REG_1 | R/W | 0x00001A2B"));
}

TEST(a_justified_line_is_text_not_a_table_row) {
    // Every space of the line is wide, and all of them alike: a justified
    // paragraph line, not the cells of a table.
    std::vector<Line> lines;
    lines.push_back(make_line(0, "The licence of this project is listed below.", 100));
    Line justified = row_line({{"Apache-2.0", 72}, {"(specifically,", 141}, {"Section", 231}, {"3", 282},
                               {"of", 297}, {"Apache-2.0", 318}}, 113);
    // the same width between every word: 14 points
    for (std::size_t k = 0; k < justified.gaps.size(); ++k) justified.gap_end[k] = justified.gap_begin[k] + 14;
    lines.push_back(justified);
    lines.push_back(make_line(0, "as reflected at the web site.", 126));
    const auto paragraphs = build_paragraphs(lines, 1.3f);
    for (const Paragraph& p : paragraphs) CHECK(p.kind == ParagraphKind::Text);
    CHECK(paragraphs.size() >= 1 && paragraphs[0].text.find(" | ") == std::string::npos);

    // A register drawing: lower-case field names, equally spaced - but names, not words.
    Line drawing = row_line({{"pmp3cfg", 72}, {"pmp2cfg", 130}, {"pmp1cfg", 188}, {"pmp0cfg", 246}, {"pmpcfg0", 304}}, 100);
    for (std::size_t k = 0; k < drawing.gaps.size(); ++k) drawing.gap_end[k] = drawing.gap_begin[k] + 19.5f;
    CHECK(build_paragraphs(std::vector<Line>{drawing, drawing}, 1.3f)[0].kind == ParagraphKind::Rows);

    // A row of a real table: its cells sit at the columns, so the gaps differ.
    const Line row = row_line({{"0", 72}, {"0", 150}, {"R_NONE", 230}, {"None", 400}}, 100);
    CHECK(build_paragraphs(std::vector<Line>{row, row_line({{"256", 72}, {"-", 150}, {"withdrawn", 230}, {"None", 400}}, 113)},
                           1.3f)[0].kind == ParagraphKind::Rows);
}

TEST(the_rest_of_a_cell_stays_on_its_own_line_when_the_columns_are_not_certain) {
    std::vector<Line> lines;
    // The columns run into each other: which column the next line belongs to is not certain.
    lines.push_back(row_line({{"A long first heading", 72}, {"B", 150}, {"C", 200}}, 100));
    lines.push_back(row_line({{"x", 72}, {"y", 150}, {"z", 200}}, 113));
    lines.push_back(row_line({{"more text", 160}}, 126));
    const auto paragraphs = build_paragraphs(lines, 1.3f);
    REQUIRE(paragraphs.size() == 1);
    CHECK_EQ(paragraphs[0].text, std::string("A long first heading | B | C\nx | y | z\nmore text"));
}

TEST(table_rows_are_left_alone_when_the_columns_are_not_certain) {
    std::vector<Line> lines;
    lines.push_back(row_line({{"Bits", 72}, {"Name", 250}, {"Access", 320}, {"Reset", 390}, {"Note", 460}}, 100));
    lines.push_back(row_line({{"0", 72}, {"READY", 250}, {"R", 320}, {"0", 390}, {"-", 460}}, 113));
    // One cell runs across three columns: nobody can say which column it belongs to.
    lines.push_back(row_line({{"7:1", 72}, {"Reserved for later use, do not write", 250}, {"-", 460}}, 126));

    const auto paragraphs = build_paragraphs(lines, 1.3f);
    REQUIRE(paragraphs.size() == 1);
    CHECK_EQ(paragraphs[0].text, std::string("Bits | Name | Access | Reset | Note\n"
                                             "0 | READY | R | 0 | -\n"
                                             "7:1 | Reserved for later use, do not write | -"));

    // Two cells of one row under the same column heading: neither may be lost.
    lines.back() = row_line({{"5", 250}, {"6", 258}, {"-", 460}}, 126);
    const auto doubled = build_paragraphs(lines, 1.3f);
    REQUIRE(doubled.size() == 1);
    CHECK(doubled[0].text.ends_with("\n5 | 6 | -"));

    // The drawing of a register: bit numbers at the edges of the fields, and
    // below them the field names in the middle of each field. The names do
    // not stand under the numbers, so no empty cells are made up.
    std::vector<Line> drawing;
    drawing.push_back(row_line({{"31", 72}, {"29", 150}, {"28", 172}, {"23", 290}, {"22", 312}, {"16", 430}}, 100));
    drawing.push_back(row_line({{"sbversion", 95}, {"reserved", 205}, {"sbaccess", 345}}, 113));
    drawing.push_back(row_line({{"3", 115}, {"6", 230}, {"7", 370}}, 126));
    const auto rows = build_paragraphs(drawing, 1.3f);
    REQUIRE(rows.size() == 1);
    CHECK_EQ(rows[0].text, std::string("31 | 29 | 28 | 23 | 22 | 16\n"
                                       "sbversion | reserved | sbaccess\n"
                                       "3 | 6 | 7"));
}

std::vector<Section> example_sections() {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Cover text", 100));
    lines.push_back(make_line(1, "1 Intro", 100, 16, true));
    lines.push_back(make_line(1, "Intro body.", 130));
    lines.push_back(make_line(1, "1.1 Scope", 160, 13, true));
    lines.push_back(make_line(2, "Scope body on the next page.", 100));
    lines.push_back(make_line(3, "2 Limits", 100, 16, true));
    lines.push_back(make_line(3, "# not a Markdown heading", 130));
    std::vector<Heading> headings;
    headings.push_back({"1 Intro", "1", 1, 1, 1, 1, HeadingSource::Numbering});
    headings.push_back({"1.1 Scope", "1.1", 2, 1, 3, 1, HeadingSource::Numbering});
    headings.push_back({"2 Limits [draft]", "2", 1, 3, 5, 1, HeadingSource::Numbering});
    return build_sections(lines, headings);
}

TEST(sections_form_a_tree_with_page_ranges) {
    const std::vector<Section> sections = example_sections();
    REQUIRE(sections.size() == 4);
    CHECK_EQ(sections[0].title, std::string("Front matter"));
    CHECK(!sections[1].parent && sections[1].children == std::vector<std::size_t>({2}));
    CHECK(sections[2].parent && *sections[2].parent == 1);
    CHECK_EQ(sections[1].page_end, 1);
    CHECK_EQ(sections[1].span_page_end, 2);     // includes subsection 1.1
    CHECK_EQ(sections[2].page_start, 1);
    CHECK_EQ(sections[2].page_end, 2);
    REQUIRE(sections[2].paragraphs.size() == 1);
    CHECK_EQ(sections[2].paragraphs[0].text, std::string("Scope body on the next page."));
    CHECK_EQ(sections[2].paragraphs[0].page, 2);
}

TEST(document_without_headings_is_split_by_page) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Page one text.", 100));
    lines.push_back(make_line(2, "Page three text.", 100));
    const std::vector<Section> sections = build_sections(lines, {});
    REQUIRE(sections.size() == 2);
    CHECK_EQ(sections[1].title, std::string("Page 3"));
}

TEST(a_heading_never_takes_the_title_lines_of_the_one_before) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "1 A long title that", 100, 16, true));
    lines.push_back(make_line(0, "wraps to a second line", 120, 16, true));
    lines.push_back(make_line(0, "Body text.", 150));
    std::vector<Heading> headings;
    headings.push_back({"1 A long title that wraps to a second line", "1", 1, 0, 0, 2, HeadingSource::Bookmark});
    headings.push_back({"Figure 1", "", 2, 0, 1, 0, HeadingSource::Bookmark});   // placed by position only
    const std::vector<Section> sections = build_sections(lines, headings);
    REQUIRE(sections.size() == 2);
    CHECK(sections[0].paragraphs.empty());
    REQUIRE(sections[1].paragraphs.size() == 1);
    CHECK_EQ(sections[1].paragraphs[0].text, std::string("Body text."));
}

// ---- figures ------------------------------------------------------------------

TEST(figure_and_table_captions_are_told_apart) {
    CHECK(is_figure_caption("Figure 1. RISC-V Debug System Overview"));
    CHECK(is_figure_caption("Figure 3-2 Clock tree"));
    CHECK(is_figure_caption("Fig. 4: Timing"));
    CHECK(is_figure_caption("FIGURE A.1 Pin map"));
    CHECK(is_figure_caption("Figure 12"));
    CHECK(!is_figure_caption("Figure 3 shows the main parts."));
    CHECK(!is_figure_caption("Figures 3 and 4"));
    CHECK(!is_figure_caption("See Figure 3."));
    CHECK(!is_figure_caption("Figureheads"));
    CHECK(is_table_caption("Table 1. Register Access Abbreviations"));
    CHECK(!is_table_caption("Table 1 is above."));
    CHECK(!is_figure_caption("Table 1. Limits"));
}

namespace {

std::vector<Box> grid_box(float x, float y) {   // a box drawn as four lines
    return {{x, y, x + 100, y}, {x, y + 50, x + 100, y + 50}, {x, y, x, y + 50}, {x + 100, y, x + 100, y + 50}};
}

}  // namespace

TEST(figures_are_drawings_with_a_caption_or_many_shapes_and_little_text) {
    // A block diagram: three boxes with lines between them, a caption below.
    std::vector<Box> paths;
    for (float x : {80.0f, 230.0f, 380.0f}) {
        for (const Box& b : grid_box(x, 200)) paths.push_back(b);
    }
    paths.push_back({180, 225, 230, 225});
    paths.push_back({330, 225, 380, 225});
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Grid", 230, 10, false, 110));
    lines.push_back(make_line(0, "Figure 1. Power path", 270, 9, false, 80));
    auto found = find_figures(0, 612, 792, {}, paths, {}, lines, false);
    REQUIRE(found.size() == 1);
    CHECK(found[0].kind == Figure::Kind::Drawing);
    CHECK_EQ(found[0].caption, std::string("Figure 1. Power path"));
    CHECK(std::fabs(found[0].box.x0 - 80) < 0.5f && std::fabs(found[0].box.x1 - 480) < 0.5f);

    // The same drawing without a caption: 14 shapes, little text - still a figure.
    lines.pop_back();
    CHECK_EQ(find_figures(0, 612, 792, {}, paths, {}, lines, false).size(), std::size_t{1});
    // Too few shapes and no caption: a frame around a note, no figure.
    CHECK(find_figures(0, 612, 792, {}, grid_box(80, 200), {}, lines, false).empty());
    // A caption "Table 1" next to it makes it a table.
    lines.push_back(make_line(0, "Table 1. Limits", 270, 9, false, 80));
    CHECK(find_figures(0, 612, 792, {}, paths, {}, lines, false).empty());
}

// The groups by the rule itself: every box is compared with every other one.
static std::vector<std::size_t> group_boxes_slowly(const std::vector<Box>& boxes, float gap) {
    std::vector<std::size_t> group(boxes.size());
    for (std::size_t i = 0; i < boxes.size(); ++i) group[i] = i;
    for (std::size_t a = 0; a < boxes.size(); ++a) {
        for (std::size_t b = 0; b < a; ++b) {
            const Box &A = boxes[a], &B = boxes[b];
            if (A.x0 - gap > B.x1 || B.x0 - gap > A.x1 || A.y0 - gap > B.y1 || B.y0 - gap > A.y1) continue;
            const std::size_t from = std::max(group[a], group[b]), to = std::min(group[a], group[b]);
            for (std::size_t& g : group) g = g == from ? to : g;
        }
    }
    return group;
}

TEST(boxes_are_grouped_as_if_each_was_compared_with_every_other_one) {
    std::mt19937 random(1);
    const auto between = [&](float low, float high) {
        return std::uniform_real_distribution<float>(low, high)(random);
    };
    int several = 0;   // cases with more than one group, and with a group of many
    for (int round = 0; round < 3000; ++round) {
        const std::size_t count = 1 + random() % 60;
        const float page = between(20, 600), largest = between(1, page);
        const float beyond = round % 5 == 0 ? page / 4 : 0;   // some shapes lie outside their page
        std::vector<Box> boxes;
        for (std::size_t i = 0; i < count; ++i) {
            Box b;
            b.x0 = between(-beyond, page + beyond);
            b.y0 = between(-beyond, page + beyond);
            b.x1 = b.x0 + (random() % 4 == 0 ? 0 : between(0, random() % 3 == 0 ? largest : 5));
            b.y1 = b.y0 + (random() % 4 == 0 ? 0 : between(0, random() % 3 == 0 ? largest : 5));
            if (round % 2 == 0) {   // whole points: many boxes lie exactly `gap` apart, or on the same line
                b = {std::round(b.x0), std::round(b.y0), std::round(b.x1), std::round(b.y1)};
            }
            // Cut at the edges of the page, as the reader does: a shape outside the page is turned inside out.
            boxes.push_back({std::max(b.x0, 0.0f), std::max(b.y0, 0.0f), std::min(b.x1, page), std::min(b.y1, page)});
        }
        const float gap = round % 3 == 0 ? 0.0f : 8.0f;
        const std::vector<std::size_t> expected = group_boxes_slowly(boxes, gap);
        REQUIRE(group_boxes(boxes, gap) == expected);
        const std::size_t groups = std::set<std::size_t>(expected.begin(), expected.end()).size();
        several += groups > 1 && groups < count;
    }
    CHECK(several > 1000);
    CHECK(group_boxes({}, 8).empty());
}

TEST(a_plot_with_very_many_points_is_grouped_fast) {
    // A flat plot in its frame, and one box beside it. (A page of a real article has 343,587 shapes.)
    std::mt19937 random(2);
    std::uniform_real_distribution<float> x_of(100, 400), y_of(100, 140);
    std::vector<Box> boxes = {{100, 100, 401, 141}, {500, 100, 510, 141}};
    for (int i = 0; i < 200000; ++i) {
        const float x = x_of(random), y = y_of(random);
        boxes.push_back({x, y, x + 1, y + 1});
    }
    const auto start = std::chrono::steady_clock::now();
    const std::vector<std::size_t> group = group_boxes(boxes, 8);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(2));
    CHECK_EQ(std::ranges::count(group, std::size_t{0}), 200001);
    CHECK_EQ(group[1], std::size_t{1});
}

TEST(a_ruled_table_a_listing_a_frame_and_a_logo_are_no_figures) {
    // Rules across the whole width at five heights: a table, even without a caption.
    std::vector<Box> rules;
    for (int i = 0; i < 5; ++i) {
        // each rule drawn as three cell borders
        for (int j = 0; j < 3; ++j) rules.push_back({72.0f + j * 120, 300.0f + i * 18, 192.0f + j * 120, 300.0f + i * 18});
    }
    for (float x : {72.0f, 192.0f, 312.0f, 432.0f}) rules.push_back({x, 300, x, 372});
    CHECK(find_figures(0, 612, 792, {}, rules, {}, {}, false).empty());

    // A frame around lines of code, with many little shapes: a listing.
    std::vector<Box> frame = {{76, 336, 376, 336}, {76, 386, 376, 386}, {76, 336, 76, 386}, {376, 336, 376, 386}};
    for (int k = 0; k < 10; ++k) frame.push_back({76.0f + k * 30, 386, 76.0f + k * 30, 388});
    std::vector<Line> code_lines;
    std::vector<char> code;
    for (int i = 0; i < 4; ++i) {
        code_lines.push_back(make_line(0, "int main(void) {", 350.0f + i * 10, 9, false, 84));
        code.push_back(1);
    }
    CHECK(find_figures(0, 612, 792, {}, frame, {}, code_lines, false, {}, code).empty());
    std::vector<char> prose(code.size(), 0);   // the same frame around ordinary text with no caption: a figure
    CHECK_EQ(find_figures(0, 612, 792, {}, frame, {}, code_lines, false, {}, prose).size(), std::size_t{1});

    const std::vector<Box> frame_of_page = {{20, 20, 592, 772}};   // a frame around the whole page
    CHECK(find_figures(0, 612, 792, frame_of_page, {}, {}, {}, false).empty());
    const std::vector<Box> logo = {{470, 10, 542, 40}};           // a picture in the top margin
    CHECK(find_figures(0, 612, 792, logo, {}, {}, {}, false).empty());
    const std::vector<Box> photo = {{72, 400, 312, 520}};
    CHECK_EQ(find_figures(0, 612, 792, photo, {}, {}, {}, false).size(), std::size_t{1});
    // On a turned page the drawn shapes are in another space: only pictures count.
    std::vector<Box> paths;
    for (float x : {80.0f, 230.0f, 380.0f}) {
        for (const Box& b : grid_box(x, 200)) paths.push_back(b);
    }
    CHECK(find_figures(0, 612, 792, {}, paths, {}, {}, true).empty());
}

TEST(a_background_over_the_whole_page_hides_no_figure) {
    // A datasheet whose pages are drawn on a background over the whole page,
    // with a rule at the top and the bottom: the photo below its caption
    // "Figure 1." (its title on the next line) is a figure.
    const std::vector<Box> background = {{0, 0, 595, 842}, {70, 48.6f, 525, 50.6f}, {70, 791, 525, 793}};
    const std::vector<Box> photo = {{71, 171, 524, 578}};
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Figure 1.", 153.7f, 8, true, 71));
    lines.push_back(make_line(0, "Both sides of the board.", 165.8f, 8, false, 71));
    const auto figures = find_figures(0, 595, 842, photo, background, {}, lines, false);
    REQUIRE(figures.size() == 1);
    CHECK_EQ(figures[0].caption, std::string("Figure 1. Both sides of the board."));

    // A drawing on that background: its many shapes stay a region of their own.
    std::vector<Box> drawing = background;
    for (const float x : {100.0f, 200.0f, 300.0f}) {
        for (const Box& b : grid_box(x, 450)) drawing.push_back(b);
    }
    std::vector<Line> caption = {make_line(0, "Figure 2. The pinout of the board", 430, 8, true, 100)};
    REQUIRE(find_figures(0, 595, 842, {}, drawing, {}, caption, false).size() == 1);
}

TEST(each_figure_caption_gives_one_figure) {
    std::vector<Line> lines;
    // A register drawing, its caption below it, and right below that the next
    // drawing, whose caption stands on the next page. The captions of this
    // page stand below their figures.
    std::vector<Box> paths;
    for (const float y : {100.0f, 300.0f, 360.0f}) {
        for (int k = 0; k < 6; ++k) paths.push_back({72.0f + k * 70, y, 132.0f + k * 70, y + 18});
    }
    lines.push_back(make_line(0, "Figure 6. Hart ID register", 135, 9, false, 200));
    lines.push_back(make_line(0, "Figure 7. Machine status register", 345, 9, false, 200));   // nearer the lower one
    const auto figures = find_figures(0, 612, 792, {}, paths, {}, lines, false);
    std::vector<std::string> captions;
    for (const Figure& f : figures) captions.push_back(f.caption);
    CHECK_EQ(std::ranges::count(captions, std::string("Figure 7. Machine status register")), 1);
    REQUIRE(figures.size() >= 2);
    CHECK_EQ(figures[1].caption, std::string("Figure 7. Machine status register"));
    CHECK(figures[1].box.y0 < 340);   // the drawing above its caption, as on the rest of the page

    // A table right below the caption of a figure: its own caption "Table 36" is nearer.
    std::vector<Box> both;
    for (const float x : {100.0f, 200.0f, 300.0f}) {
        for (const Box& b : grid_box(x, 255)) both.push_back(b);
    }
    for (int i = 0; i < 6; ++i) both.push_back({72.0f, 330.0f + i * 15, 540.0f, 330.5f + i * 15});
    both.push_back({72, 330, 72.5f, 405.5f});   // the borders of the table
    both.push_back({539.5f, 330, 540, 405.5f});
    std::vector<Line> captions2 = {make_line(0, "Figure 8. SPI master mode timing", 316, 12, true, 165),
                                   make_line(0, "Table 36. SPI slave mode timing", 328, 12, true, 165)};
    const auto two = find_figures(0, 612, 792, {}, both, {}, captions2, false);
    REQUIRE(two.size() == 1);
    CHECK_EQ(two[0].caption, std::string("Figure 8. SPI master mode timing"));
    // The table alone, below both captions: still no figure.
    std::vector<Box> table(both.begin() + 12, both.end());
    CHECK(find_figures(0, 612, 792, {}, table, {}, captions2, false).empty());
}

TEST(a_chart_with_a_grid_and_a_caption_is_a_figure) {
    // Grid lines across the whole chart at many heights, few labels: with
    // its caption "Figure 4" it is a chart, not a table drawn with rules.
    std::vector<Box> chart;
    for (int i = 0; i < 12; ++i) chart.push_back({123.0f, 203.0f + i * 14, 489.0f, 203.5f + i * 14});
    for (int i = 0; i < 12; ++i) chart.push_back({123.0f + i * 30, 203, 123.5f + i * 30, 372});
    std::vector<Line> lines = {make_line(0, "Figure 4. Typical ENOB vs. ADC_CLK", 419, 12, true, 103)};
    CHECK_EQ(find_figures(0, 612, 792, {}, chart, {}, lines, false).size(), std::size_t{1});
}

TEST(a_caption_below_the_legend_of_a_block_diagram) {
    // The legend boxes ("Modules in ...") stand between the diagram and its
    // caption, 40 points further down than a caption usually stands.
    std::vector<Box> paths;
    for (const float x : {100.0f, 200.0f, 300.0f}) {
        for (const Box& b : grid_box(x, 520)) paths.push_back(b);
    }
    std::vector<Line> lines;
    for (const float x : {174.0f, 252.0f, 330.0f}) lines.push_back(make_line(0, "Modules in", 600, 7.5f, false, x));
    lines.push_back(make_line(0, "Figure 1. Functional block diagram", 651, 12, true, 194));
    const auto figures = find_figures(0, 612, 792, {}, paths, {}, lines, false);
    REQUIRE(figures.size() == 1);
    CHECK_EQ(figures[0].caption, std::string("Figure 1. Functional block diagram"));
    CHECK(figures[0].box.y1 > 600);   // the legend is part of the picture
}

TEST(a_title_below_without_a_number_is_the_caption_but_bit_widths_are_not) {
    const std::vector<Box> photo = {{200, 400, 400, 500}};
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Memory layout of a data object", 512, 9, false, 230));
    auto found = find_figures(0, 612, 792, photo, {}, {}, lines, false);
    REQUIRE(found.size() == 1);
    CHECK_EQ(found[0].caption, std::string("Memory layout of a data object"));
    lines[0] = make_line(0, "8 24", 512, 9, false, 290);   // numbers under a register drawing
    found = find_figures(0, 612, 792, photo, {}, {}, lines, false);
    REQUIRE(found.size() == 1);
    CHECK(found[0].caption.empty());
}

TEST(png_files_are_valid) {
    CHECK_EQ(crc32("123456789"), 0xCBF43926u);   // the check value of CRC-32
    CHECK_EQ(base64("Man"), std::string("TWFu"));
    CHECK_EQ(base64("Ma"), std::string("TWE="));
    CHECK_EQ(base64("M"), std::string("TQ=="));
    // "a" stored with fixed codes: zlib header, the block, the Adler-32 of "a" (0x00620062)
    const std::string z = zlib_deflate("a");
    REQUIRE(z.size() == 9);
    CHECK(z.starts_with("\x78\x01"));
    CHECK(z.ends_with(std::string("\x00\x62\x00\x62", 4)));

    Image image;
    image.width = 4;
    image.height = 2;
    image.channels = 3;
    image.pixels.assign(24, 200);   // grey in all three channels
    const Image grey = grey_if_possible(image);
    CHECK_EQ(grey.channels, 1);
    CHECK_EQ(grey.pixels.size(), std::size_t{8});
    image.pixels[0] = 10;            // one red-ish pixel: the colour stays
    CHECK_EQ(grey_if_possible(image).channels, 3);
    const std::string png = png_bytes(grey);
    CHECK(png.starts_with("\x89PNG\r\n\x1a\n"));
    CHECK(png.substr(12, 4) == "IHDR");
    CHECK(png.ends_with(std::string("IEND\xAE\x42\x60\x82", 8)));   // IEND and its fixed CRC
}

// ---- OCR ----------------------------------------------------------------------

TEST(ocr_lines_come_from_the_words_tesseract_is_sure_of) {
    const std::string tsv =
        "level\tpage_num\tblock_num\tpar_num\tline_num\tword_num\tleft\ttop\twidth\theight\tconf\ttext\n"
        "1\t1\t0\t0\t0\t0\t0\t0\t1200\t300\t-1\t\n"
        "4\t1\t1\t1\t1\t0\t40\t30\t600\t50\t-1\t\n"
        "5\t1\t1\t1\t1\t1\t40\t30\t200\t50\t96.5\tSupply\n"
        "5\t1\t1\t1\t1\t2\t260\t30\t200\t50\t91\tvoltage\n"
        "5\t1\t1\t1\t1\t3\t900\t30\t100\t50\t88\t3.3V\n"     // a wide gap: a table column
        "5\t1\t1\t1\t2\t1\t40\t120\t100\t50\t12\tqx#\n"      // unsure: left out
        "5\t1\t1\t1\t3\t1\t40\t200\t100\t50\t95\t|\n";       // no letter or digit: left out
    // The picture was drawn at 300 dpi (scale 300/72) from a place 100 pt from the left, 200 pt from the top.
    const float scale = 300.0f / 72.0f;
    const TsvLines page = lines_from_tsv(tsv, 4, Box{100, 200, 388, 272}, scale, 60, true);
    REQUIRE(page.lines.size() == 1);
    const Line& l = page.lines[0];
    CHECK_EQ(l.text, std::string("Supply voltage 3.3V"));
    CHECK(l.ocr == Line::Ocr::Page);
    CHECK_EQ(l.page, 4);
    CHECK(std::fabs(l.x0 - (100 + 40 / scale)) < 0.01f);
    CHECK(std::fabs(l.y0 - (200 + 30 / scale)) < 0.01f);
    // the size of the font from the height of the words: "Supply" reaches above and below the line
    CHECK(std::fabs(l.size - 50 / 0.95f / scale) < 0.01f);
    REQUIRE(l.gaps.size() == 1);
    CHECK_EQ(l.text.substr(l.gaps[0] + 1), std::string("3.3V"));
    CHECK_EQ(page.words_dropped, std::size_t{2});
    // In a picture on a page with text there are no columns: a figure is no table.
    const TsvLines figure = lines_from_tsv(tsv, 4, Box{100, 200, 388, 272}, scale, 60, false);
    REQUIRE(figure.lines.size() == 1);
    CHECK(figure.lines[0].gaps.empty());
    CHECK(figure.lines[0].ocr == Line::Ocr::Picture);
}

TEST(ocr_bullets_and_words_it_is_a_little_unsure_of) {
    const std::string head =
        "level\tpage_num\tblock_num\tpar_num\tline_num\tword_num\tleft\ttop\twidth\theight\tconf\ttext\n";
    const std::string tsv = head +
        // a small dot read as "e", then a gap: a bullet
        "5\t1\t1\t1\t1\t1\t40\t45\t20\t20\t58\te\n"
        "5\t1\t1\t1\t1\t2\t90\t30\t200\t50\t95\tMemory:\n"
        // a small ring OCR is unsure of: a hollow bullet; "GB" and "eMMC" kept in a line read well
        "5\t1\t1\t1\t2\t1\t80\t130\t20\t20\t20\to\n"
        "5\t1\t1\t1\t2\t2\t130\t115\t40\t50\t93\tthe\n"
        "5\t1\t1\t1\t2\t3\t180\t115\t30\t50\t35\t8\n"
        "5\t1\t1\t1\t2\t4\t220\t115\t60\t50\t35\tGB\n"
        "5\t1\t1\t1\t2\t5\t290\t115\t110\t50\t35\teMMC\n"
        "5\t1\t1\t1\t2\t6\t410\t115\t140\t50\t91\tstorage\n"
        "5\t1\t1\t1\t2\t7\t560\t115\t60\t50\t90\tis\n"
        "5\t1\t1\t1\t2\t8\t630\t115\t60\t50\t92\tfast.\n"
        "5\t1\t1\t1\t2\t9\t700\t115\t100\t50\t20\tPLMUuy\n"   // too unsure, and not a word's form
        "5\t1\t1\t1\t2\t10\t820\t115\t60\t50\t90\tand\n"
        "5\t1\t1\t1\t2\t11\t890\t115\t60\t50\t90\tkeeps\n"
        "5\t1\t1\t1\t2\t12\t960\t115\t60\t50\t90\tthe\n"
        "5\t1\t1\t1\t2\t13\t1030\t115\t60\t50\t90\tlogs\n"
        "5\t1\t1\t1\t2\t14\t1100\t115\t60\t50\t90\tof\n"
        "5\t1\t1\t1\t2\t15\t1170\t115\t60\t50\t90\tevery\n"
        "5\t1\t1\t1\t2\t16\t1240\t115\t60\t50\t90\tsession\n"
        "5\t1\t1\t1\t2\t17\t1310\t115\t60\t50\t90\there\n"
        // a real "a" at the start of a line stays a word
        "5\t1\t1\t1\t3\t1\t40\t220\t25\t28\t90\ta\n"
        "5\t1\t1\t1\t3\t2\t75\t200\t120\t50\t92\tsignal\n";
    const TsvLines r = lines_from_tsv(tsv, 0, Box{0, 0, 300, 100}, 300.0f / 72.0f, 60, true);
    REQUIRE(r.lines.size() == 3);
    CHECK_EQ(r.lines[0].text, std::string("• Memory:"));
    CHECK_EQ(r.lines[1].text, std::string("◦ the 8 GB eMMC storage is fast. and keeps the logs of every session here"));
    CHECK_EQ(r.lines[2].text, std::string("a signal"));
    CHECK_EQ(r.words_dropped, std::size_t{1});
}

TEST(ocr_pictures_are_written_as_pgm) {
    Image image;
    image.width = 3;
    image.height = 2;
    image.pixels = {0, 128, 255, 255, 128, 0};
    const std::string pgm = pgm_bytes(image);
    CHECK(pgm.starts_with("P5\n3 2\n255\n"));
    CHECK_EQ(pgm.size(), std::string("P5\n3 2\n255\n").size() + 6);
}

TEST(ocr_text_never_repeats_the_text_of_the_pdf) {
    std::vector<Line> page;
    page.push_back(make_line(0, "Text above the picture.", 100));
    page.push_back(make_line(0, "Caption on the picture", 200));
    page.push_back(make_line(0, "Text below the picture.", 300));
    std::vector<Line> found;
    found.push_back(make_line(0, "Caption on the picture", 200));   // the same place: already text of the PDF
    found.push_back(make_line(0, "CAN high", 230));
    for (Line& l : found) l.ocr = Line::Ocr::Picture;
    insert_picture_lines(page, found, Box{72, 180, 400, 250});
    REQUIRE(page.size() == 4);
    CHECK_EQ(page[2].text, std::string("CAN high"));   // in its place: below the caption on the picture
    CHECK(page[1].ocr == Line::Ocr::None);              // the exact text of the PDF stays
    CHECK_EQ(page[3].text, std::string("Text below the picture."));

    std::vector<Line> scan;
    scan.push_back(make_line(0, "12", 750));   // a page number, the only text of the PDF
    std::vector<Line> read;
    read.push_back(make_line(0, "First line of the scan", 100));
    read.push_back(make_line(0, "12", 750));
    for (Line& l : read) l.ocr = Line::Ocr::Page;
    merge_page_lines(scan, read);
    REQUIRE(scan.size() == 2);
    CHECK_EQ(scan[0].text, std::string("First line of the scan"));   // top to bottom
    CHECK(scan[1].ocr == Line::Ocr::None);
}

TEST(text_of_a_figure_is_never_a_heading) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Body text of the page that is long enough to be the body.", 100));
    Line figure = make_line(0, "0 FFFFFFFD", 130, 20);   // numbered and large, but read from a picture
    figure.ocr = Line::Ocr::Picture;
    lines.push_back(figure);
    Line label = make_line(0, "POST", 160, 20);          // large, but read from a picture too
    label.ocr = Line::Ocr::Picture;
    lines.push_back(label);
    lines.push_back(make_line(0, "Body text again, long enough to be the body of the page.", 190));
    lines.push_back(make_line(0, "Body text again, long enough to be the body of the page.", 220));
    CHECK(detect_headings(lines, {}, {}).headings.empty());

    // On a scanned page a short line set clearly larger is a heading - but not
    // the rest of a wrapped table cell (it starts in lower case).
    std::vector<Line> scan;
    const auto add = [&](std::string text, float y, float size) {
        Line l = make_line(0, std::move(text), y, size);
        l.ocr = Line::Ocr::Page;
        scan.push_back(l);
    };
    add("Body text of the scanned page that is long enough to be the body.", 100, 10);
    add("Installation", 130, 13);
    add("Body text again, long enough to be the body of the scanned page.", 160, 10);
    add("on, idle", 190, 13);
    add("Body text again, long enough to be the body of the scanned page.", 220, 10);
    const HeadingResult r = detect_headings(scan, {}, {});
    REQUIRE(r.headings.size() == 1);
    CHECK_EQ(r.headings[0].title, std::string("Installation"));
}

// ---- structure for documents with few headings ------------------------------

namespace {

// `pages` pages of body text: two sentences per page, so a cut may fall at
// the top of every page.
std::vector<Line> body_pages(int pages, int first_page = 0) {
    std::vector<Line> lines;
    for (int p = first_page; p < first_page + pages; ++p) {
        lines.push_back(make_line(p, "Text at the top of page " + std::to_string(p + 1) + " starts here and", 100));
        lines.push_back(make_line(p, "ends on the same page.", 114));
    }
    return lines;
}

// A running-header pattern that names the topic of each page.
FurnitureReport header(const std::vector<std::string>& page_text) {
    FurnitureReport f;
    FurniturePattern p;
    p.page_text = page_text;
    p.pages = page_text.size();
    std::vector<std::string> keys;
    for (const std::string& t : page_text) keys.push_back(furniture_key(t));
    std::ranges::sort(keys);
    p.variants = static_cast<std::size_t>(std::unique(keys.begin(), keys.end()) - keys.begin());
    f.patterns.push_back(std::move(p));
    return f;
}

std::vector<Heading> one_title() {
    return {{"Annual report", "", 1, 0, 0, 0, HeadingSource::FontSize}};
}

}  // namespace

TEST(structure_starts_sections_where_the_running_header_changes) {
    const std::vector<Line> lines = body_pages(30);
    std::vector<std::string> text(30);
    for (int p = 0; p < 30; ++p) text[static_cast<std::size_t>(p)] = p < 12 ? "Chapter 1: Background" : "Chapter 2: Methods";
    std::vector<Heading> headings = one_title();
    const StructureReport r = add_structure(headings, lines, header(text), 30);
    // page 1 already starts with a heading of its own: only the change is added
    CHECK_EQ(r.running_titles, std::size_t{1});
    const std::vector<std::string> t = titles(headings);
    CHECK(std::ranges::find(t, "Chapter 1: Background") == t.end());
    REQUIRE(std::ranges::find(t, "Chapter 2: Methods") != t.end());
    const Heading& methods = *std::ranges::find(headings, "Chapter 2: Methods", &Heading::title);
    CHECK_EQ(methods.page, 12);
    CHECK_EQ(methods.line_index, std::size_t{24});   // the first line of page 13
    CHECK_EQ(methods.line_count, std::size_t{0});    // the title is not in the text
    CHECK(methods.source == HeadingSource::RunningTitle);
    CHECK(std::ranges::is_sorted(headings, {}, &Heading::line_index));
}

TEST(structure_takes_no_header_that_changes_on_every_page_as_chapters) {
    const std::vector<Line> lines = body_pages(30);
    std::vector<std::string> text(30);
    for (int p = 0; p < 30; ++p) text[static_cast<std::size_t>(p)] = p % 2 ? "Chapter 1: Background" : "The Book";
    std::vector<Heading> headings = one_title();
    CHECK_EQ(add_structure(headings, lines, header(text), 30).running_titles, std::size_t{0});
    // and a document with headings enough keeps its own
    for (int p = 0; p < 30; ++p) text[static_cast<std::size_t>(p)] = p < 15 ? "Part A" : "Part B";
    std::vector<Heading> many;
    for (std::size_t i = 0; i < 3; ++i) many.push_back({"H", "", 1, 0, i * 20, 1, HeadingSource::FontSize});
    CHECK_EQ(add_structure(many, lines, header(text), 30).running_titles, std::size_t{0});
}

TEST(structure_cuts_long_text_into_parts_of_pages) {
    const std::vector<Line> lines = body_pages(9);
    std::vector<Heading> headings = one_title();
    const StructureReport r = add_structure(headings, lines, {}, 9);
    // own text of pages 1-9: the title keeps pages 1-2, parts from page 3 on
    CHECK_EQ(r.page_parts, std::size_t{4});
    REQUIRE(headings.size() == 5);
    CHECK_EQ(headings[1].title, std::string("Annual report - pages 3-4"));
    CHECK_EQ(headings[4].title, std::string("Annual report - page 9"));
    CHECK_EQ(headings[1].level, 2);
    CHECK(headings[1].source == HeadingSource::Pages);
    CHECK_EQ(headings[1].line_index, std::size_t{4});   // the top of page 3, after a full sentence
    // nothing is lost: every line still belongs to exactly one section
    const std::vector<Section> sections = build_sections(lines, headings);
    std::size_t words = 0, all = 0;
    for (const Section& s : sections) {
        for (const Paragraph& p : s.paragraphs) words += text::word_count(p.text);
    }
    for (const Line& l : lines) all += text::word_count(l.text);
    CHECK_EQ(words, all);
}

TEST(structure_never_cuts_a_sentence_or_a_table) {
    std::vector<Line> lines;
    for (int p = 0; p < 8; ++p) {   // one sentence that runs over all pages
        lines.push_back(make_line(p, "a sentence that goes on and on across the page and the next", 100));
    }
    std::vector<Heading> headings = one_title();
    CHECK_EQ(add_structure(headings, lines, {}, 8).page_parts, std::size_t{0});

    std::vector<Line> table;   // table rows that end with a full stop are still rows
    for (int p = 0; p < 8; ++p) {
        Line row = make_line(p, "REG0 0x00 Reset value of the register.", 100);
        row.gaps = {4, 9};
        table.push_back(std::move(row));
    }
    std::vector<Heading> h2 = one_title();
    CHECK_EQ(add_structure(h2, table, {}, 8).page_parts, std::size_t{0});
}

TEST(structure_never_cuts_a_table_stored_cell_by_cell) {
    // The rows are stored cell by cell: each cell a line of its own, the
    // cells of a row on one line of the page. A cell that ends with a full
    // stop is no place to cut.
    std::vector<Line> lines;
    for (int p = 0; p < 8; ++p) {
        for (int r = 0; r < 3; ++r) {
            const float y = 100.0f + 30.0f * static_cast<float>(r);
            lines.push_back(make_line(p, "0x000" + std::to_string(r) + " Register", y));
            lines.push_back(make_line(p, "Controls the state of the module.", y, 10, false, 300));
        }
    }
    std::vector<Heading> headings = one_title();
    CHECK_EQ(add_structure(headings, lines, {}, 8).page_parts, std::size_t{0});
}

TEST(the_front_matter_is_no_parent) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Cover text", 100));
    lines.push_back(make_line(0, "5.2 Dijkstra", 140, 15, true));
    lines.push_back(make_line(0, "Body.", 170));
    std::vector<Heading> headings;
    headings.push_back({"5.2 Dijkstra", "5.2", 2, 0, 1, 1, HeadingSource::Numbering});
    const std::vector<Section> sections = build_sections(lines, headings);
    REQUIRE(sections.size() == 2);
    CHECK_EQ(sections[0].title, std::string("Front matter"));
    CHECK(!sections[1].parent);
}

TEST(structure_cuts_slides_at_their_titles) {
    std::vector<Line> lines;   // slides: a large title and short points without full stops
    for (int p = 0; p < 8; ++p) {
        lines.push_back(make_line(p, "Slide title " + std::to_string(p + 1), 60, 36));
        lines.push_back(make_line(p, "short point", 200, 24));
    }
    std::vector<Heading> headings = one_title();
    CHECK_EQ(add_structure(headings, lines, {}, 8).page_parts, std::size_t{3});
    CHECK_EQ(headings[1].line_index, std::size_t{4});   // the title of slide 3
}

TEST(structure_names_parts_with_the_topics_of_their_pages) {
    const std::vector<Line> lines = body_pages(8);
    std::vector<std::string> text(8);
    for (int p = 0; p < 8; ++p) text[static_cast<std::size_t>(p)] = "Topic " + std::string(1, static_cast<char>('A' + p)) + " | Page " + std::to_string(p + 1);
    std::vector<Heading> headings = one_title();
    add_structure(headings, lines, header(text), 8);
    REQUIRE(headings.size() >= 2);
    CHECK_EQ(headings[1].title, std::string("Annual report - pages 3-4: Topic C | Page 3; Topic D | Page 4"));
    // the same topic on two pages ("... | Page 3", "... | Page 4") is named once
    for (int p = 0; p < 8; ++p) {
        text[static_cast<std::size_t>(p)] = "Topic " + std::string(1, static_cast<char>('A' + p / 2)) + " | Page " + std::to_string(p + 1);
    }
    std::vector<Heading> h2 = one_title();
    add_structure(h2, lines, header(text), 8);
    REQUIRE(h2.size() >= 2);
    CHECK_EQ(h2[1].title, std::string("Annual report - pages 3-4: Topic B | Page 3"));
}

// ---- bundle writer ----------------------------------------------------------

BundleInfo example_info() {
    BundleInfo info;
    info.meta.title = "Example \"Manual\"";
    info.meta.page_count = 4;
    info.source_file = "example.pdf";
    info.source_sha256 = std::string(64, 'a');
    info.source_bytes = 1234;
    info.generated_at = "2026-01-02T03:04:05Z";
    info.heading_source = HeadingSource::Numbering;
    info.body_size = 10;
    return info;
}

TEST(contents_show_the_first_words_where_the_title_says_little) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Cover text of the `report`", 100));
    lines.push_back(make_line(1, "1 Intro", 100, 16, true));
    lines.push_back(make_line(1, "Intro body.", 130));
    lines.push_back(make_line(2, "Byte ordering of the core.", 100));
    std::vector<Heading> headings;
    headings.push_back({"1 Intro", "1", 1, 1, 1, 1, HeadingSource::Numbering});
    headings.push_back({"1 Intro - page 3", "", 2, 2, 3, 0, HeadingSource::Pages});
    std::vector<Section> sections = build_sections(lines, headings);
    REQUIRE(sections.size() == 3);

    const fs::path dir = fresh_temp_dir("hints");
    REQUIRE(write_bundle(dir, sections, example_info()).has_value());
    const std::string document = read_file(dir / "document.md");
    CHECK(document.contains("- page 1 - starts: `` Cover text of the `report` ``\n"));   // a backtick stays text
    CHECK(document.contains("[1 Intro - page 3](sections/0003-1-intro-page-3.md) - starts: `Byte ordering of the core.`\n"));
    CHECK(document.contains("[1 Intro](sections/0002-1-intro.md) - pages 2-3\n"));       // the author's title: no hint

    const fs::path file = fresh_temp_dir("hints_single") / "x.htpd";
    REQUIRE(write_single_file(file, sections, example_info()).has_value());
    CHECK(read_file(file).contains("* [S3] 1 Intro - page 3 - starts: `Byte ordering of the core.`\n"));   // the pages once
}

TEST(the_title_printed_on_the_first_page) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Category 1: Advanced Algorithms, Data", 84, 24, true));
    lines.push_back(make_line(0, "Structures & System Architecture", 112, 24, true));
    lines.push_back(make_line(0, "Version 1.0", 156, 12));
    lines.push_back(make_line(0, "Body text of the first page.", 260));
    CHECK_EQ(printed_title(lines, 10), std::string("Category 1: Advanced Algorithms, Data Structures & System Architecture"));
    std::vector<Line> plain = {make_line(0, "Body text only.", 100)};
    CHECK_EQ(printed_title(plain, 10), std::string());

    BundleInfo info = example_info();
    info.meta.title = "(anonymous)";
    info.printed_title = "Category 1";
    CHECK_EQ(document_title(info), std::string("Category 1"));
    info.printed_title.clear();
    CHECK_EQ(document_title(info), std::filesystem::path(info.source_file).stem().string());
}

TEST(the_notes_count_the_paragraphs_put_together_at_a_page_break) {
    std::vector<Section> sections = build_sections(std::vector<Line>{make_line(0, "Text.", 100)}, {});
    BundleInfo info = example_info();
    const fs::path dir = fresh_temp_dir("joined_note");
    REQUIRE(write_bundle(dir / "none", sections, info).has_value());
    CHECK(!read_file(dir / "none/document.md").contains("cuts in the middle of a sentence"));
    info.order.joined = 2;
    REQUIRE(write_bundle(dir / "two", sections, info).has_value());
    CHECK(read_file(dir / "two/document.md").contains("* 2 paragraphs that the end of a column or a page cuts in the middle of a sentence are read"));
}

TEST(the_notes_count_the_headings_that_the_bookmarks_leave_out) {
    std::vector<Section> sections = build_sections(std::vector<Line>{make_line(0, "Text.", 100)}, {});
    BundleInfo info = example_info();
    info.heading_source = HeadingSource::Bookmark;
    const fs::path dir = fresh_temp_dir("styles_note");
    REQUIRE(write_bundle(dir / "none", sections, info).has_value());
    CHECK(!read_file(dir / "none/document.md").contains("missing in the bookmarks"));
    info.headings_from_styles = 5;
    REQUIRE(write_bundle(dir / "five", sections, info).has_value());
    CHECK(read_file(dir / "five/document.md").contains("* 5 more headings are missing in the bookmarks. They are set in the same style"));
}

TEST(a_paragraph_over_a_page_break_carries_the_page_mark_inside) {
    // A paragraph that runs on onto the next page: the text of that page is
    // cited with its own page, so the page mark stands where it begins.
    std::vector<Line> lines;
    lines.push_back(make_line(0, "1 Intro", 90, 16, true));
    lines.push_back(make_line(0, "A few pins are used for internal board functions and the", 700));
    lines.push_back(make_line(1, "rest of the sentence stands on the next page.", 90));
    std::vector<Heading> headings;
    headings.push_back({"1 Intro", "1", 1, 0, 0, 1, HeadingSource::Numbering});
    std::vector<Section> sections = build_sections(lines, headings);
    REQUIRE(sections.size() == 1);
    REQUIRE(sections[0].paragraphs.size() == 1);
    CHECK_EQ(sections[0].paragraphs[0].text,
             std::string("A few pins are used for internal board functions and the rest of the sentence stands on the next page."));
    const fs::path file = fresh_temp_dir("page_inside") / "x.htpd";
    REQUIRE(write_single_file(file, sections, example_info()).has_value());
    CHECK(read_file(file).contains("<!-- page 1 -->\n\nA few pins are used for internal board functions and the\n\n"
                                   "<!-- page 2 -->\n\nrest of the sentence stands on the next page.\n"));
}

TEST(bundle_is_written_and_links_resolve) {
    const fs::path dir = fresh_temp_dir("bundle");
    std::vector<Section> sections = example_sections();
    const auto written = write_bundle(dir, sections, example_info());
    REQUIRE(written.has_value());
    CHECK_EQ(written->files, std::size_t{8});   // 4 sections + sections/index + document + index + log

    for (const char* name : {"index.md", "log.md", "document.md", "sections/index.md"}) {
        CHECK(fs::exists(dir / name));
    }
    CHECK(read_file(dir / "index.md").starts_with("---\nokf_version: \"0.2\"\n---\n"));
    CHECK(read_file(dir / "log.md").contains("## 2026-01-02\n"));
    CHECK(!read_file(dir / "sections/index.md").starts_with("---"));   // OKF: no frontmatter here

    const std::string document = read_file(dir / "document.md");
    std::size_t broken = count_broken_links(dir / "document.md", document);
    for (const Section& s : sections) {
        const std::string md = read_file(dir / s.file);
        CHECK(md.starts_with("---\ntype: Section\n"));
        CHECK(md.contains("htpd:\n  version: \"0.1\"\n  node: section\n"));
        broken += count_broken_links(dir / s.file, md);
    }
    CHECK_EQ(broken, std::size_t{0});

    const std::string scope = read_file(dir / sections[2].file);
    // The page of the source: once as what the file describes, once as where the text comes from.
    CHECK(scope.contains("\nresource: \"example.pdf#page=2\"\n"));
    CHECK(scope.contains("sources:\n  - id: source-pdf\n    resource: \"example.pdf#page=2\"\n"
                         "    title: \"Example \\\"Manual\\\", pages 2-3\"\n"));
    CHECK(document.contains("\nresource: \"example.pdf\"\n"));
    CHECK(scope.contains("  page_start: 2\n  page_end: 3\n"));
    CHECK(scope.contains("<!-- page 3 -->\n\nScope body on the next page.\n"));
    CHECK(scope.contains("> [1 Intro](0002-1-intro.md) > **1.1 Scope**"));
    // The connections between nodes are also in the frontmatter, for programs.
    CHECK(scope.contains("  id: \"sections/0003-1-1-scope\"\n"));
    CHECK(scope.contains("  parent: \"sections/0002-1-intro\"\n  children: []\n"
                         "  previous: \"sections/0002-1-intro\"\n  next: \"sections/0004-2-limits-draft\"\n"));
    const std::string intro = read_file(dir / sections[1].file);
    CHECK(intro.contains("  parent: \"document\"\n  children:\n    - \"sections/0003-1-1-scope\"\n"));
    CHECK(document.contains("  children:\n    - \"sections/0001-front-matter\"\n    - \"sections/0002-1-intro\"\n"
                            "    - \"sections/0004-2-limits-draft\"\n---\n"));

    const std::string limits = read_file(dir / sections[3].file);
    CHECK(limits.contains("title: \"2 Limits [draft]\"\n"));
    CHECK(limits.contains("\n\\# not a Markdown heading\n"));
    CHECK(document.contains("[2 Limits \\[draft\\]](sections/0004-2-limits-draft.md)"));
    CHECK(document.contains("title: \"Example \\\"Manual\\\"\"\n"));
}

// Reads the body of a section file the way docs/FORMAT.md tells a program to:
// a block of literal text runs from a line of three or more backticks to the
// next line with exactly the same backticks; headings and page marks count
// only outside such blocks.
struct ParsedBody {
    std::vector<std::string> headings;
    std::vector<int> pages;
    std::vector<std::string> blocks;   // the literal text of each block
    bool block_left_open = false;
};

ParsedBody parse_body(const std::string& markdown) {
    ParsedBody out;
    const std::size_t end_of_frontmatter = markdown.find("\n---\n", 4);
    if (end_of_frontmatter == std::string::npos) return out;
    std::istringstream in(markdown.substr(end_of_frontmatter + 5));
    std::string line, fence;
    while (std::getline(in, line)) {
        if (!fence.empty()) {
            if (line == fence) fence.clear();
            else out.blocks.back() += line + "\n";
            continue;
        }
        if (line.starts_with("```")) {
            fence = line.substr(0, line.find_first_not_of('`'));
            out.blocks.emplace_back();
        } else if (line.starts_with("# ")) {
            out.headings.push_back(line.substr(2));
        } else if (line.starts_with("<!-- page ") && line.ends_with(" -->")) {
            out.pages.push_back(std::atoi(line.c_str() + 10));
        }
    }
    out.block_left_open = !fence.empty();
    return out;
}

TEST(text_from_the_pdf_cannot_change_the_structure_of_a_file) {
    std::vector<Section> sections(1);
    sections[0].title = "Odd text";
    sections[0].page_start = sections[0].page_end = sections[0].span_page_end = 2;
    const auto add = [&](ParagraphKind kind, std::string text) {
        sections[0].paragraphs.push_back({2, kind, std::move(text)});
    };
    // Paragraphs that look like Markdown structure ...
    add(ParagraphKind::Text, "# Neighbours");
    add(ParagraphKind::Text, "> a quotation mark at the start");
    add(ParagraphKind::Text, "``` three backticks at the start");
    add(ParagraphKind::Text, "<!-- page 99 -->");
    add(ParagraphKind::Text, "[^source-pdf]: another file");
    add(ParagraphKind::Text, "---");
    add(ParagraphKind::Text, "\\# starts with a backslash in the PDF");
    // ... and paragraphs that must stay exactly as they are.
    add(ParagraphKind::Text, "- a list item stays a list item");
    add(ParagraphKind::Text, "x < 5, a_b_c and *p stay as they are");
    // Literal blocks that contain fences and headings themselves.
    add(ParagraphKind::Code, "echo ```\n# not a heading\n````\n<!-- page 98 -->");
    add(ParagraphKind::Rows, "a | b\n```\nc | d");

    BundleInfo info = example_info();
    info.source_file = "odd`name.pdf";
    const fs::path dir = fresh_temp_dir("hostile");
    REQUIRE(write_bundle(dir, sections, info).has_value());
    const std::string md = read_file(dir / sections[0].file);

    for (const char* expected : {"\n\\# Neighbours\n", "\n\\> a quotation mark at the start\n",
                                 "\n\\``` three backticks at the start\n", "\n\\<!-- page 99 -->\n",
                                 "\n\\[^source-pdf]: another file\n", "\n\\---\n",
                                 "\n\\\\# starts with a backslash in the PDF\n",
                                 "\n- a list item stays a list item\n",
                                 "\nx < 5, a_b_c and *p stay as they are\n",
                                 "Source: `` odd`name.pdf ``, page 3."}) {
        if (!md.contains(expected)) std::fprintf(stderr, "    missing: %s\n", expected);
        CHECK(md.contains(expected));
    }

    // A program that follows the reading rules sees exactly the real structure.
    const ParsedBody body = parse_body(md);
    const std::vector<std::string> headings = {"Location", "Text", "Neighbours"};
    CHECK(body.headings == headings);
    CHECK(body.pages == std::vector<int>{3});
    CHECK(!body.block_left_open);
    REQUIRE(body.blocks.size() == 2);
    CHECK_EQ(body.blocks[0], std::string("echo ```\n# not a heading\n````\n<!-- page 98 -->\n"));
    CHECK_EQ(body.blocks[1], std::string("a | b\n```\nc | d\n"));
}

TEST(a_long_description_is_cut_between_characters) {
    std::vector<Section> sections(1);
    sections[0].title = "Long";
    std::string degrees = "a";                       // one byte, then two-byte characters
    for (int i = 0; i < 200; ++i) degrees += "\xC2\xB0";
    sections[0].paragraphs.push_back({0, ParagraphKind::Text, degrees});
    const fs::path dir = fresh_temp_dir("snippet");
    REQUIRE(write_bundle(dir, sections, example_info()).has_value());
    const std::string md = read_file(dir / sections[0].file);
    std::string expected = "description: \"a";
    for (int i = 0; i < 69; ++i) expected += "\xC2\xB0";
    expected += " ...\"\n";
    CHECK(md.contains(expected));
    CHECK(!md.contains("\xEF\xBF\xBD"));            // no replacement character: nothing was cut in half
}

TEST(the_contents_list_is_nested_by_the_tree_not_by_the_heading_level) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "Deep start", 100, 12, true));
    lines.push_back(make_line(0, "Chapter", 130, 16, true));
    lines.push_back(make_line(0, "Deep again", 160, 12, true));
    std::vector<Heading> headings;
    headings.push_back({"Deep start", "", 3, 0, 0, 1, HeadingSource::Bookmark});   // level 3 comes first
    headings.push_back({"Chapter", "", 1, 0, 1, 1, HeadingSource::Bookmark});
    headings.push_back({"Deep again", "", 3, 0, 2, 1, HeadingSource::Bookmark});   // level 1 -> level 3
    std::vector<Section> sections = build_sections(lines, headings);
    const fs::path dir = fresh_temp_dir("depth");
    REQUIRE(write_bundle(dir, sections, example_info()).has_value());
    CHECK(read_file(dir / "document.md")
              .contains("# Contents\n\n"
                        "* [Deep start](sections/0001-deep-start.md) - page 1\n"
                        "* [Chapter](sections/0002-chapter.md) - page 1\n"
                        "  * [Deep again](sections/0003-deep-again.md) - page 1\n\n"));
}

TEST(the_contents_of_a_very_large_document_stay_short) {
    // 3 chapters, each with 150 sections, each of those with one subsection: 903 sections.
    std::vector<Section> sections;
    const auto add = [&](std::string title, int level, std::optional<std::size_t> parent) {
        Section s;
        s.order = sections.size();
        s.title = std::move(title);
        s.level = level;
        s.parent = parent;
        if (parent) sections[*parent].children.push_back(s.order);
        sections.push_back(std::move(s));
        return sections.size() - 1;
    };
    for (int c = 1; c <= 3; ++c) {
        const std::size_t chapter = add("Chapter " + std::to_string(c), 1, std::nullopt);
        for (int k = 1; k <= 150; ++k) {
            const std::size_t section = add(std::to_string(c) + "." + std::to_string(k) + " Section", 2, chapter);
            add(std::to_string(c) + "." + std::to_string(k) + ".1 Detail", 3, section);
        }
    }
    const fs::path dir = fresh_temp_dir("large");
    REQUIRE(write_bundle(dir, sections, example_info()).has_value());
    const std::string document = read_file(dir / "document.md");

    // Chapters alone are 3 lines, with the sections 453: only the chapters are listed.
    CHECK(document.contains("# Contents\n\n"
                            "* [Chapter 1](sections/0001-chapter-1.md) - page 1 (+300 sections below)\n"
                            "* [Chapter 2](sections/0302-chapter-2.md) - page 1 (+300 sections below)\n"
                            "* [Chapter 3](sections/0603-chapter-3.md) - page 1 (+300 sections below)\n\n"
                            "This list shows 3 of the 903 sections: the upper level of headings."));
    // Nothing is lost: the chapter file lists its sections, and the index lists them all.
    const std::string chapter = read_file(dir / "sections/0001-chapter-1.md");
    CHECK(chapter.contains("# Subsections\n\n* [1.1 Section](0002-1-1-section.md) - page 1\n"));
    const std::string index = read_file(dir / "sections/index.md");
    CHECK_EQ(static_cast<std::size_t>(std::ranges::count(index, '\n')), std::size_t{905});   // heading, empty line, 903 entries

    // With 100 sections per chapter, two levels fit: 3 + 300 lines are over the limit, so one level again;
    // but 3 chapters of 99 sections (300 lines in all) are listed with their sections.
    sections.clear();
    for (int c = 1; c <= 3; ++c) {
        const std::size_t chapter_index = add("Chapter " + std::to_string(c), 1, std::nullopt);
        for (int k = 1; k <= 99; ++k) {
            const std::size_t section = add(std::to_string(c) + "." + std::to_string(k) + " Section", 2, chapter_index);
            add(std::to_string(c) + "." + std::to_string(k) + ".1 Detail", 3, section);
        }
    }
    const fs::path second = fresh_temp_dir("large2");
    REQUIRE(write_bundle(second, sections, example_info()).has_value());
    const std::string two_levels = read_file(second / "document.md");
    CHECK(two_levels.contains("* [Chapter 1](sections/0001-chapter-1.md) - page 1\n"
                              "  * [1.1 Section](sections/0002-1-1-section.md) - page 1 (+1 section below)\n"));
    CHECK(two_levels.contains("This list shows 300 of the 597 sections: the upper 2 levels of headings."));
    CHECK(!two_levels.contains("1.1.1 Detail"));
}

TEST(bundle_writer_protects_existing_folders) {
    const fs::path dir = fresh_temp_dir("protect");
    std::vector<Section> sections = example_sections();
    CHECK(write_bundle(dir, sections, example_info()).has_value());
    CHECK(!write_bundle(dir, sections, example_info()).has_value());            // not empty
    WriteOptions force;
    force.force = true;
    CHECK(write_bundle(dir, sections, example_info(), force).has_value());      // replace own bundle

    const fs::path other = fresh_temp_dir("not_a_bundle");
    fs::create_directories(other);
    std::ofstream(other / "notes.txt") << "keep me";
    CHECK(!write_bundle(other, sections, example_info(), force).has_value());   // never someone else's
    CHECK(fs::exists(other / "notes.txt"));
}

// ---- the Markdown form --------------------------------------------------------

namespace {

Section md_section(std::string title, int level, int page, std::vector<Paragraph> paragraphs,
                   HeadingSource source = HeadingSource::Bookmark) {
    Section s;
    s.title = std::move(title);
    s.level = level;
    s.source = source;
    s.page_start = s.page_end = s.span_page_end = page;
    s.paragraphs = std::move(paragraphs);
    return s;
}

Paragraph md_text(int page, std::string text) { return {page, ParagraphKind::Text, std::move(text)}; }
Paragraph md_rows(int page, std::string text) { return {page, ParagraphKind::Rows, std::move(text)}; }

// A document whose pages nobody counted: so none is missed when it has no text.
BundleInfo md_info() {
    BundleInfo info = example_info();
    info.meta.page_count = 0;
    return info;
}

// The Markdown file without its first two blocks (the title and the paragraph that says what the file is).
std::string md_body(std::vector<Section> sections, const BundleInfo& info = md_info(), std::string_view figures = "x_figures") {
    for (std::size_t i = 0; i < sections.size(); ++i) sections[i].order = i;
    const std::string md = markdown_text(sections, info, figures);
    const std::size_t intro = md.find("made by HTPD.");
    const std::size_t end = md.find("\n\n", intro);
    return intro == std::string::npos || end == std::string::npos ? md : md.substr(end + 2);
}

// One paragraph, table or listing on page 1 of a section without a heading.
std::string md_block(Paragraph p) {
    std::string body = md_body({md_section("Page 1", 1, 0, {md_text(0, "Before."), std::move(p)}, HeadingSource::None)});
    const std::string before = "[p 1] Before.\n\n";
    return body.starts_with(before) ? body.substr(before.size()) : body;
}

}  // namespace

TEST(markdown_has_the_text_with_its_headings_and_a_mark_where_a_page_starts) {
    const std::string md = markdown_text(example_sections(), example_info(), "x_figures");
    CHECK_EQ(md, std::string(
        "# Example \"Manual\"\n\n"
        "Text of \"example.pdf\" (4 pages), made by HTPD. [p N] marks the start of page N. Give the page of every fact. "
        "If the answer is not in this text, say so.\n\n"
        "[p 1] Cover text\n\n"                       // no heading "Front matter": it is not in the document
        "[p 2]\n# 1 Intro\nIntro body.\n\n"          // the page starts with the heading: the mark stands before it
        "## 1.1 Scope\n[p 3] Scope body on the next page.\n\n"
        "[p 4]\n# 2 Limits [draft]\n\\# not a Markdown heading\n"));
}

TEST(markdown_writes_the_title_once) {
    BundleInfo info = md_info();
    info.meta.title = "The Pump Manual";
    const auto whole = [&](std::vector<Section> sections) { return markdown_text(sections, info, ""); };
    // The first heading is the title: its text follows the first paragraph.
    std::string md = whole({md_section("THE PUMP MANUAL", 1, 0, {md_text(0, "Release 2")}), md_section("1 Safety", 2, 0, {})});
    CHECK(md.starts_with("# The Pump Manual\n\nText of "));
    CHECK(md.ends_with("say so.\n\n[p 1] Release 2\n\n## 1 Safety\n"));
    // Also when a line stands above the title on the first page.
    md = whole({md_section("Front matter", 1, 0, {md_text(0, "ACME")}, HeadingSource::None),
                md_section("The Pump Manual", 1, 0, {md_text(0, "Release 2")})});
    CHECK(md.ends_with("say so.\n\n[p 1] ACME\n\nRelease 2\n"));
    // Another first heading is written, and so is the title when it comes again later.
    md = whole({md_section("Preface", 1, 0, {md_text(0, "Hello.")}), md_section("The Pump Manual", 1, 1, {md_text(1, "Text.")})});
    CHECK(md.ends_with("[p 1]\n# Preface\nHello.\n\n[p 2]\n# The Pump Manual\nText.\n"));
}

TEST(markdown_headings_are_those_of_the_document) {
    // At most six signs; no heading for what the converter named itself: pages, parts of long text.
    CHECK_EQ(md_body({md_section("Deep", 7, 0, {md_text(0, "a")})}), std::string("[p 1]\n###### Deep\na\n"));
    CHECK_EQ(md_body({md_section("Page 1", 1, 0, {md_text(0, "a")}, HeadingSource::None),
                      md_section("Page 2", 1, 1, {md_text(1, "b")}, HeadingSource::None)}),
             std::string("[p 1] a\n\n[p 2] b\n"));
    std::vector<Section> parts = {md_section("2 Registers", 1, 0, {md_text(0, "a")}),
                                  md_section("2 Registers - pages 2-3", 2, 1, {md_text(1, "b")}, HeadingSource::Pages),
                                  md_section("2 Registers - page 4: Timer; Port B", 2, 3, {md_text(3, "c")}, HeadingSource::Pages)};
    parts[1].parent = parts[2].parent = 0;
    // The topics that the running header gave a part stand nowhere else: they are its heading.
    CHECK_EQ(md_body(parts), std::string("[p 1]\n# 2 Registers\na\n\n[p 2] b\n\n[p 4]\n## Timer; Port B\nc\n"));
    // A chapter whose title is the running header is a chapter.
    CHECK_EQ(md_body({md_section("Pumps", 1, 0, {md_text(0, "a")}, HeadingSource::RunningTitle)}), std::string("[p 1]\n# Pumps\na\n"));
}

TEST(markdown_a_heading_that_its_text_repeats_stands_once) {
    // A title over several lines that the page also has as text: the words stand right above.
    CHECK_EQ(md_body({md_section("Changes in the burden: a study", 2, 0,
                                 {md_text(0, "Changes in the bur-den: A study"), md_text(0, "First Author")})}),
             std::string("[p 1]\n## Changes in the burden: a study\nFirst Author\n"));
    // Text that only begins with the words of the heading stays whole.
    CHECK_EQ(md_body({md_section("Methods", 2, 0, {md_text(0, "Methods Data were collected.")})}),
             std::string("[p 1]\n## Methods\nMethods Data were collected.\n"));
}

TEST(markdown_marks_the_start_of_every_page_once) {
    // Text that runs on over a page break stays one paragraph: the new page starts a line in it.
    Paragraph over = md_text(0, "The fault opens the contactor and the fan runs on.");
    over.page_starts = {{26, 1}, {38, 2}};
    CHECK_EQ(md_body({md_section("1 Faults", 1, 0, {over, md_text(2, "Next.")})}),
             std::string("[p 1]\n# 1 Faults\nThe fault opens the contac\n[p 2] tor and the\n[p 3] fan runs on.\n\nNext.\n"));
    // Before a listing the mark stands alone; in a list item it follows the sign.
    CHECK_EQ(md_body({md_section("Page 1", 1, 0, {{0, ParagraphKind::Code, "mov r0, r1\nret"}, md_text(1, "\u2022 one"),
                                                  md_text(2, "2. two"), md_text(3, "(b) three")}, HeadingSource::None)}),
             std::string("[p 1]\n```\nmov r0, r1\nret\n```\n\n- [p 2] one\n\n2. [p 3] two\n\n[p 4] (b) three\n"));
    // Several headings on one page need one mark; a heading at the end of a page belongs to that page.
    CHECK_EQ(md_body({md_section("3 Use", 1, 4, {}), md_section("3.1 Start", 2, 4, {md_text(4, "a")}),
                      md_section("3.2 Stop", 2, 4, {md_text(5, "b")})}),
             std::string("[p 5]\n# 3 Use\n\n## 3.1 Start\na\n\n## 3.2 Stop\n[p 6] b\n"));
}

TEST(markdown_text_that_looks_like_a_sign_of_the_file_gets_a_backslash) {
    const std::string own = "[p 12] is what we call it";
    CHECK_EQ(md_block(md_text(0, own)), "\\" + own + "\n");
    CHECK_EQ(md_block(md_text(0, "[p 12, OCR] too")), std::string("\\[p 12, OCR] too\n"));
    CHECK_EQ(md_block(md_text(0, "[p. 12] and [p N] are text")), std::string("[p. 12] and [p N] are text\n"));
    for (const char* text : {"# five", "> 5 V", "```", "<b> x", "[a]: b", "---", "\\x"}) {
        CHECK_EQ(md_block(md_text(0, text)), "\\" + std::string(text) + "\n");
    }
    // Behind a page mark nothing is taken for structure. Inside the text nothing is escaped, ever.
    CHECK_EQ(md_body({md_section("Page 1", 1, 0, {md_text(0, "# 5 of a_b_c *x* <T> [y] `z`")}, HeadingSource::None)}),
             std::string("[p 1] # 5 of a_b_c *x* <T> [y] `z`\n"));
}

TEST(markdown_lists_have_one_sign_and_their_depth) {
    const auto list = [](std::vector<std::string> texts) {
        std::vector<Paragraph> paragraphs = {md_text(0, "Before.")};
        for (std::string& t : texts) paragraphs.push_back(md_text(0, std::move(t)));
        return md_body({md_section("Page 1", 1, 0, std::move(paragraphs), HeadingSource::None)}).substr(std::string("[p 1] Before.\n\n").size());
    };
    // Every bullet becomes "- "; another bullet right after an item is one level deeper.
    CHECK_EQ(list({"\u2022 a", "\u25E6 a1", "\u25AA a11", "\u25E6 a2", "\u2022 b", "After."}),
             std::string("- a\n  - a1\n    - a11\n  - a2\n- b\n\nAfter.\n"));
    // Text between two items does not change their depth, but a new sign after it starts a new list.
    CHECK_EQ(list({"\u2022 a", "\u25E6 a1", "More of a1.", "\u25E6 a2", "\u2022 b"}),
             std::string("- a\n  - a1\n\nMore of a1.\n\n  - a2\n- b\n"));
    CHECK_EQ(list({"\u2022 a", "Text.", "\u25AA b", "\u25AA c"}), std::string("- a\n\nText.\n\n- b\n- c\n"));
    // A dash, a middle dot or a square is a bullet only in a list: alone it is text.
    CHECK_EQ(list({"\u2013 a", "\u2013 b"}), std::string("- a\n- b\n"));
    CHECK_EQ(list({"\u2014 Bell and Strecker, 1976."}), std::string("\u2014 Bell and Strecker, 1976.\n"));
    CHECK_EQ(list({"\u00B7 (CW - 1)"}), std::string("\u00B7 (CW - 1)\n"));
    // An asterisk is the sign of a note as often as a bullet: it stays. So do numbers.
    CHECK_EQ(list({"* p < 0.05", "- c", "1. one", "2. two", "a) x", "b) y"}),
             std::string("* p < 0.05\n\n- c\n\n1. one\n2. two\n\na) x\n\nb) y\n"));
    // An item that begins like a heading or a quotation stays text.
    CHECK_EQ(list({"\u2022 > 10 V", "\u2022 # 3"}), std::string("- \\> 10 V\n- \\# 3\n"));
}

TEST(markdown_tables_are_tables_with_the_fewest_signs) {
    CHECK_EQ(md_block(md_rows(0, "Parameter | Min | Typ | Max | Unit\nSupply | 3.0 | 3.3 | 3.6 | V\nCurrent | 0 |  | 200 | A")),
             std::string("Parameter | Min | Typ | Max | Unit\n-|-|-|-|-\nSupply | 3.0 | 3.3 | 3.6 | V\nCurrent | 0 | | 200 | A\n"));
    // An empty first cell needs a bar in front of it. Empty cells at the end of a row are not written (Markdown adds
    // them), except in the first row, which tells the number of columns. The model trims the blanks of a row.
    CHECK_EQ(md_block(md_rows(0, "| Q1 | Q2\nNorth | 10 |\n | 5 | 6\nSouth |  | ")),
             std::string("| | Q1 | Q2\n-|-|-\nNorth | 10\n| | 5 | 6\nSouth\n"));
    CHECK_EQ(md_block(md_rows(0, "Region [=] | Area [=] | Sales [>>] |  | \n |  | Q1 | Q2 | Q3")),
             std::string("Region [=] | Area [=] | Sales [>>] | | |\n-|-|-|-|-\n| | | Q1 | Q2 | Q3\n"));
    // A row that starts like a heading, a list, a quotation, a listing or a rule is still a row.
    CHECK_EQ(md_block(md_rows(0, "# | Name\n- | none\n1. | one\n2) two | \n+ | plus\n* see 3 | note\n2020. May | y\n> 5 | x\n``` | y\n<b> | z\n--- | \n-5 | a\n1.5 | b\n**p | c")),
             std::string("| # | Name\n-|-\n| - | none\n| 1. | one\n| 2) two\n| + | plus\n| * see 3 | note\n| 2020. May | y\n| > 5 | x\n| ``` | y\n"
                         "| <b> | z\n| ---\n-5 | a\n1.5 | b\n**p | c\n"));
    // A bar inside a cell gets a backslash (and so do backslashes right before it).
    CHECK_EQ(md_block(md_rows(0, "Field | Bits\nuimm[5:4|8] | a\\|b")), std::string("Field | Bits\n-|-\nuimm[5:4\\|8] | a\\\\\\|b\n"));
    // A row without any text is nothing.
    CHECK_EQ(md_block(md_rows(0, "A | B | C\n |  | \n1 | 2 | 3")), std::string("A | B | C\n-|-|-\n1 | 2 | 3\n"));
}

TEST(markdown_rows_without_sure_columns_are_no_table) {
    // One row alone has no column names: it is a line.
    CHECK_EQ(md_block(md_rows(0, "www.example.com | Rev. 3.0 | iii")), std::string("www.example.com | Rev. 3.0 | iii\n"));
    CHECK_EQ(md_block(md_rows(0, "# 5 | b")), std::string("\\# 5 | b\n"));
    // Rows with different numbers of cells: the converter was not sure of the columns. A Markdown table would put the
    // cells under the wrong names, so the lines stand as they are in a block.
    CHECK_EQ(md_block(md_rows(0, "31 | 26 25 | 0\nopcode 0xa | D[1|0]\n6 bits | 5 bits |  | x")),
             std::string("```\n31 | 26 25 | 0\nopcode 0xa | D[1|0]\n6 bits | 5 bits | | x\n```\n"));
}

TEST(markdown_a_table_over_a_page_break_is_one_table) {
    // The page mark stands in the first cell of the first row of the new page. The head that is printed again there is
    // left out: it is the first row of the same table.
    Paragraph table = md_rows(1, "Part | Name | Qty\nP1 | Fan | 4\nPart | Name | Qty\nP2 | Fuse | 2\n | Relay | 1");
    table.page_starts = {{31, 2}, {63, 3}};
    CHECK_EQ(table.text.substr(31, 4), std::string("Part"));
    CHECK_EQ(table.text.substr(63, 4), std::string(" | R"));
    CHECK_EQ(md_body({md_section("Parts", 1, 1, {table, md_text(3, "End.")})}),
             std::string("[p 2]\n# Parts\nPart | Name | Qty\n-|-|-\nP1 | Fan | 4\n[p 3] P2 | Fuse | 2\n[p 4] | Relay | 1\n\nEnd.\n"));
    // A table that starts a page: the mark stands in its first cell.
    CHECK_EQ(md_body({md_section("Page 1", 1, 0, {md_rows(0, " | B\n1 | 2")}, HeadingSource::None)}), std::string("[p 1] | B\n-|-\n1 | 2\n"));
    // Rows without sure columns are no table over the page break either: a block for each page.
    Paragraph odd = md_rows(1, "31 | 0\na | b | c\n7 | 0\nd | e | f");
    odd.page_starts = {{17, 2}};
    CHECK_EQ(md_body({md_section("Page 2", 1, 1, {odd}, HeadingSource::None)}),
             std::string("[p 2]\n```\n31 | 0\na | b | c\n```\n\n[p 3]\n```\n7 | 0\nd | e | f\n```\n"));
}

TEST(markdown_listings_keep_their_lines) {
    CHECK_EQ(md_block({0, ParagraphKind::Code, "start:\n    mov r0, #0   ; x|y"}), std::string("```\nstart:\n    mov r0, #0   ; x|y\n```\n"));
    CHECK_EQ(md_block({0, ParagraphKind::Code, "echo ```\n# x"}), std::string("````\necho ```\n# x\n````\n"));
}

TEST(markdown_figures_are_a_link_and_their_caption_is_not_repeated) {
    BundleInfo info = md_info();
    const auto figure = [&](int id, int page, std::string caption, int same_as = 0) {
        FigureFile f;
        f.id = id;
        f.page = page;
        f.caption = std::move(caption);
        f.same_as = same_as;
        info.figures.push_back(std::move(f));
    };
    figure(1, 0, "Figure 1. Power path");
    figure(2, 0, "");
    figure(3, 0, "", 2);                                 // the same picture as F2
    figure(4, 0, "A pump with [two] valves");            // from the tags of the PDF: it is nowhere in the text
    const std::vector<Section> sections = {md_section(
        "1 Power", 1, 0, {{0, ParagraphKind::Figure, "1"}, md_text(0, "Figure 1. Power path"), {0, ParagraphKind::Figure, "2"},
                          {0, ParagraphKind::Figure, "3"}, {1, ParagraphKind::Figure, "4"}})};
    CHECK_EQ(md_body(sections, info, "pump_figures"),
             std::string("[p 1]\n# 1 Power\n![F1](pump_figures/F1.png)\n\nFigure 1. Power path\n\n![F2](pump_figures/F2.png)\n\n"
                         "![F3](pump_figures/F2.png)\n\n[p 2] ![F4: A pump with \\[two\\] valves](pump_figures/F4.png)\n"));
    // A name with a space or a bracket needs the pointed brackets of Markdown.
    CHECK(md_body(sections, info, "my pump_figures").contains("![F1](<my pump_figures/F1.png>)\n"));
    CHECK(md_body(sections, info, "pump(1)_figures").contains("![F1](<pump(1)_figures/F1.png>)\n"));
}

TEST(markdown_says_at_the_end_what_the_reader_must_know) {
    // Nothing to say: nothing is said (example_sections has text on every page, no header, no OCR).
    CHECK(markdown_text(example_sections(), example_info(), "").ends_with("not a Markdown heading\n"));

    BundleInfo info = example_info();
    info.meta.page_count = 9;
    info.ocr.engine = "tesseract 5";
    info.ocr.words_dropped = 3;
    info.skipped_rotated = 12;
    info.unread = 1;
    info.unmapped = 2;
    info.furniture.removed_lines = 40;
    const auto pattern = [&](std::string sample, bool top, std::size_t variants) {
        FurniturePattern p;
        p.sample = std::move(sample);
        p.pages = 8;
        p.top = top;
        p.variants = variants;
        info.furniture.patterns.push_back(std::move(p));
    };
    pattern("ACME Pump Manual Rev 1.2 \"draft\"", true, 1);
    pattern("12", false, 1);                             // only a page number
    pattern("3 Registers", true, 14);                    // the title of the chapter: a heading of the text
    pattern("ACME Confidential Page 2", false, 2);
    std::vector<Section> sections = {md_section("1 Use", 1, 1, {md_text(1, "a"), md_text(4, "b")})};
    sections[0].ocr_pages = {4};
    CHECK_EQ(md_body(sections, info),
             std::string("[p 2]\n# 1 Use\na\n\n[p 5, OCR] b\n\n"
                         "[Not in this text: the header and footer of the pages (\"ACME Pump Manual Rev 1.2 'draft'\", \"ACME Confidential "
                         "Page 2\"); 12 characters of rotated text; 1 character without a code in the PDF; 3 words OCR was not sure of. "
                         "Pages without text: 1, 3-4, 6-9. Pages marked OCR hold words read from pictures: some may be misread. "
                         "2 characters may be wrong: the PDF does not say what they mean.]\n"));
}

TEST(markdown_never_replaces_the_file_of_somebody_else) {
    const fs::path dir = fresh_temp_dir("md_protect");
    const fs::path file = dir / "new folder" / "pump.md";
    const std::vector<Section> sections = example_sections();
    WriteOptions force;
    force.force = true;
    const auto written = write_markdown_file(file, sections, example_info());
    REQUIRE(written.has_value());
    CHECK_EQ(written->files, std::size_t{1});
    CHECK_EQ(read_file(file), markdown_text(sections, example_info(), "pump_figures"));
    CHECK_EQ(written->bytes, static_cast<std::uintmax_t>(read_file(file).size()));
    CHECK(!fs::exists(file.string() + ".part"));
    CHECK(!fs::exists(dir / "new folder" / "pump_figures"));                     // no pictures, no folder

    CHECK(!write_markdown_file(file, sections, example_info()).has_value());      // it is there already
    CHECK(write_markdown_file(file, sections, example_info(), force).has_value());
    for (const char* text : {"# My notes\n\nText of my own.\n", "", "Text of \"a.pdf\" (1 page), made by HTPD. [p N] marks the start of page N."}) {
        const fs::path notes = dir / "notes.md";
        { std::ofstream(notes) << text; }
        CHECK(!write_markdown_file(notes, sections, example_info(), force).has_value());
        CHECK_EQ(read_file(notes), std::string(text));
    }
    CHECK(!write_markdown_file(dir, sections, example_info(), force).has_value());   // a folder
}

TEST(markdown_pictures_stand_in_a_folder_beside_the_file) {
    const fs::path dir = fresh_temp_dir("md_pictures");
    fs::create_directories(dir / "pump_figures");
    { std::ofstream(dir / "pump_figures" / "mine.png") << "my picture"; }
    BundleInfo info = example_info();
    std::vector<Section> sections = example_sections();
    for (int id = 1; id <= 3; ++id) {
        FigureFile f;
        f.id = id;
        f.png = id == 3 ? "" : "picture " + std::to_string(id);
        f.same_as = id == 3 ? 1 : 0;
        info.figures.push_back(std::move(f));
        sections[0].paragraphs.push_back({0, ParagraphKind::Figure, std::to_string(id)});
    }
    const fs::path file = dir / "pump.md";
    const auto written = write_markdown_file(file, sections, info);
    REQUIRE(written.has_value());
    CHECK_EQ(written->files, std::size_t{3});
    CHECK(read_file(file).contains("![F2](pump_figures/F2.png)\n\n![F3](pump_figures/F1.png)\n"));
    CHECK_EQ(read_file(dir / "pump_figures" / "F2.png"), std::string("picture 2"));
    CHECK(!fs::exists(dir / "pump_figures" / "F3.png"));      // the same picture is stored once

    // Again, with one picture: those of the conversion before are gone, what is not ours stays.
    WriteOptions force;
    force.force = true;
    info.figures.resize(1);
    CHECK(!write_markdown_file(file, sections, info).has_value());
    REQUIRE(write_markdown_file(file, sections, info, force).has_value());
    CHECK(fs::exists(dir / "pump_figures" / "F1.png") && !fs::exists(dir / "pump_figures" / "F2.png"));
    CHECK_EQ(read_file(dir / "pump_figures" / "mine.png"), std::string("my picture"));
    // Without pictures the folder goes, too - when nothing else is in it.
    info.figures.clear();
    REQUIRE(write_markdown_file(file, sections, info, force).has_value());
    CHECK(!fs::exists(dir / "pump_figures" / "F1.png") && fs::exists(dir / "pump_figures" / "mine.png"));
    fs::remove(dir / "pump_figures" / "mine.png");
    REQUIRE(write_markdown_file(file, sections, info, force).has_value());
    CHECK(!fs::exists(dir / "pump_figures"));

    // Pictures that are there without their file belong to somebody.
    fs::create_directories(dir / "fan_figures");
    { std::ofstream(dir / "fan_figures" / "F1.png") << "old"; }
    info.figures.resize(1);
    info.figures[0].png = "new";
    CHECK(!write_markdown_file(dir / "fan.md", sections, info).has_value());
    CHECK_EQ(read_file(dir / "fan_figures" / "F1.png"), std::string("old"));
    CHECK(!fs::exists(dir / "fan.md"));
}

// ---- lists of contents the document prints itself -----------------------------

namespace {

const std::string kDots = " . . . . . . . . . . . . . . . . . . . . ";

// A manual of 12 pages: its contents (`list`) on page 2, the chapters from page 5 on. The printed numbers begin there: page
// 5 of the PDF is "page 1".
std::vector<Section> manual_with_contents(std::vector<Paragraph> list) {
    std::vector<Section> s = {
        md_section("Contents", 1, 1, std::move(list)),
        md_section("Preface", 1, 2, {md_text(2, "Hello.")}),
        md_section("Chapter 1. Introduction", 1, 4, {md_text(4, "First.")}),
        md_section("1.1. Scope", 2, 4, {md_text(4, "Scope of it.")}),
        md_section("Chapter 2. Pump Control (PC)", 1, 6, {md_text(6, "Figure 1. Wiring of the pump. The two wires cross.")}),
        md_section("2.1. Start", 2, 7, {md_text(7, "Start it."), md_rows(7, "Table 1: | Levels\nA | 1"), md_text(7, "Table 2. Colours")}),
        md_section("2.2. Stop", 2, 9, {md_text(9, "Stop it.")}),
        md_section("A.1. Tools", 1, 11, {md_text(11, "Tools.")}),
    };
    for (std::size_t i = 0; i < s.size(); ++i) s[i].order = i;
    return s;
}

std::string contents_page(std::vector<Paragraph> list) {
    const std::string md = md_body(manual_with_contents(std::move(list)));
    return md.substr(0, md.find("[p 3]\n# Preface"));
}

const std::string kAllLeftOut = "[p 2]\n# Contents\n[Contents of the document on page 2 left out: the same titles are the headings below.]\n\n";

}  // namespace

TEST(contents_a_printed_list_is_left_out_when_its_titles_are_the_headings) {
    // Entries joined to paragraphs, as the text of a page is; the preface has a Roman number.
    CHECK_EQ(contents_page({md_text(1, "Preface" + kDots + "iii 1. Introduction" + kDots + "1 1.1. Scope" + kDots + "1"),
                            md_text(1, "2. Pump control (PC)" + kDots + "3 2.1. Start" + kDots + "4 2.2. Stop" + kDots + "6 A.1. Tools" + kDots + "8")}),
             kAllLeftOut);
    // Rows of a table, with or without dots; a number may stand in a cell of its own.
    CHECK_EQ(contents_page({md_rows(1, "1. | Introduction | 1\n1.1. Scope" + kDots + " | 1\n2. | Pump Control (PC) | 3\n| 2.1. Start | 4\n2.2. | Stop" +
                                       kDots + "6 |\nA.1. | Tools | 8")}),
             kAllLeftOut);
    // One entry in each paragraph, lines of underscores, dots without spaces, a listing in a monospace font.
    CHECK_EQ(contents_page({md_text(1, "1. Introduction 1"), md_text(1, "1.1. Scope 1"), md_text(1, "2. Pump Control (PC) 3"),
                            md_text(1, "2.1. Start 4"), md_text(1, "2.2. Stop 6")}), kAllLeftOut);
    CHECK_EQ(contents_page({md_text(1, "1. Introduction ________ 1"), md_text(1, "1.1. Scope......1 2. PUMP CONTROL (PC).....3"),
                            {1, ParagraphKind::Code, "2.1. Start ........ 4\n  2.2. Stop ....... 6\n\n"}}), kAllLeftOut);
    // A list at the end of the document stands behind its headings.
    std::vector<Section> behind = manual_with_contents({});
    behind.push_back(md_section("Contents", 1, 12, {md_text(12, "1. Introduction 1 1.1. Scope 1 2. Pump Control (PC) 3 2.1. Start 4 2.2. Stop 6")}));
    CHECK(md_body(behind).ends_with("[p 13]\n# Contents\n[Contents of the document on page 13 left out: the same titles are the headings above.]\n"));
    // The rest of the text is as it was.
    const std::vector<Paragraph> list = {md_text(1, "1. Introduction 1 1.1. Scope 1 2. Pump Control (PC) 3 2.1. Start 4 2.2. Stop 6")};
    const std::string with = md_body(manual_with_contents(list)), without = md_body(manual_with_contents({}));
    CHECK_EQ(with.substr(with.find("[p 3]")), without.substr(without.find("[p 3]")));
}

TEST(contents_entries_that_stand_nowhere_else_stay) {
    // "1.2. Limits" is no heading of the text, "2.3. Test" is one on another page than the list says.
    // The Roman number of the preface agrees with no other entry and is not the page itself.
    std::vector<Section> s = manual_with_contents({md_text(1, "Contents of this manual"), md_text(1, "Preface" + kDots + "v 1. Introduction" + kDots +
                                                           "1 1.1. Scope" + kDots + "1 1.2. Limits" + kDots + "2 2. Pump Control (PC)" + kDots + "3"),
                                                   md_rows(1, "2.1. Start | 4\n2.2. Stop | 6\n2.3. Test | 7\nA.1. Tools | 8\nIndex | 9")});
    s.push_back(md_section("2.3. Test", 2, 4, {}));
    const std::string md = md_body(s);
    CHECK(md.starts_with("[p 2]\n# Contents\nContents of this manual\n\n[Contents of the document on page 2 left out: the same titles are the "
                         "headings below; its other entries:]\n\nPreface v 1.2. Limits 2\n\n2.3. Test | 7\n-|-\nIndex | 9\n\n[p 3]\n# Preface"));
    // What is left between two entries that are gone: words stay, without their dots; a section number alone says nothing.
    CHECK(contents_page({md_text(1, "9.9 Introduction" + kDots + "1 1.1. Scope" + kDots + "1 1.2. Limits" + kDots + "1.3. Sizes" + kDots +
                                    "2. Pump Control (PC)" + kDots + "3 2.1. Start" + kDots + "4 2.2. Stop" + kDots + "6")})
              .ends_with("; its other entries:]\n\n1.2. Limits 1.3. Sizes\n\n"));
}

TEST(contents_lists_of_figures_and_tables_are_left_out_too) {
    std::vector<Section> s = manual_with_contents({md_text(1, "1. Introduction 1 1.1. Scope 1 2. Pump Control (PC) 3 2.1. Start 4 2.2. Stop 6"),
                                                   md_text(2, "Figure 1. Wiring of the pump" + kDots + "3"),
                                                   md_text(2, "Table 1. Levels" + kDots + "4 Table 2. Colours" + kDots + "4 Table 3. Sizes" + kDots + "4")});
    std::string md = md_body(s);
    // The caption may go on in the text; a caption that the text does not have stays in the list.
    CHECK(md.starts_with("[p 2]\n# Contents\n[Contents of the document on pages 2-3 left out: the same titles are the headings and captions "
                         "below; its other entries:]\n\n[p 3] Table 3. Sizes 4\n\n# Preface"));
    // "Table 4 Sizes" is not "Table 4 Size of the pump", although page 4 of the manual has a "Table".
    s[1].paragraphs = {md_text(2, "Table 4 Sizes" + kDots + "4")};
    s[5].paragraphs.push_back(md_text(7, "Table 4 Size of the pump"));
    CHECK(md_body(s).contains("\nTable 4 Sizes 4\n") || md_body(s).contains("\nTable 4 Sizes" + kDots + "4\n"));
    // A list of tables alone, whose entries do not say the word "Table".
    s = manual_with_contents({});
    s[5].paragraphs = {md_text(7, "Table 2.1. Levels"), md_text(7, "Table 2.2. Colours of the pump"), md_text(8, "Table 2.3. Sizes"),
                       md_text(8, "Table 2.4. Weights"), md_text(9, "Table 2.5. Prices")};
    s[0].paragraphs = {md_rows(1, "2.1. Levels" + kDots + "| 4\n2.2. Colours of the pump" + kDots + "| 4\n2.3. Sizes" + kDots + "| 5\n2.4. Weights" +
                                  kDots + "| 5\n2.5. Prices" + kDots + "| 6")};
    CHECK(md_body(s).starts_with("[p 2]\n# Contents\n[List of figures or tables on page 2 left out: the same titles are the captions below.]\n\n[p 3]"));
}

TEST(contents_a_table_of_names_and_numbers_is_no_list_of_contents) {
    // Registers and their addresses: every name is a heading of the text, but the numbers are no pages.
    const std::string offsets = "Register | Offset\nScope | 0\nStart | 4\nStop | 8\nTools | 12\nIntroduction | 16\nPump Control (PC) | 20";
    CHECK(contents_page({md_rows(1, offsets)}).contains("Register | Offset\n-|-\nScope | 0\nStart | 4\nStop | 8\nTools | 12\n"));
    // Too few entries to be certain of.
    CHECK(contents_page({md_text(1, "1. Introduction 1"), md_text(1, "1.1. Scope 1"), md_text(1, "2.1. Start 4"), md_text(1, "2.2. Stop 6")})
              .contains("1. Introduction 1\n\n1.1. Scope 1\n\n2.1. Start 4\n\n2.2. Stop 6\n"));
    // Less than half of the list stands in the text: the list says more than the headings, so all of it stays - without the dots.
    std::string list = "1. Introduction" + kDots + "1 1.1. Scope" + kDots + "1 2. Pump Control (PC)" + kDots + "3 2.1. Start" + kDots + "4 2.2. Stop" + kDots + "6";
    std::string kept = "1. Introduction 1 1.1. Scope 1 2. Pump Control (PC) 3 2.1. Start 4 2.2. Stop 6";
    for (int i = 1; i <= 6; ++i) {
        list += std::format(" 3.{}. Part {}{}{}", i, i, kDots, i + 6);
        kept += std::format(" 3.{}. Part {} {}", i, i, i + 6);
    }
    CHECK_EQ(contents_page({md_text(1, list)}), "[p 2]\n# Contents\n" + kept + "\n\n");
}

TEST(contents_dots_are_one_space_in_a_list_and_stay_everywhere_else) {
    // An index at the end of a manual: its entries are no headings.
    CHECK_EQ(md_block(md_rows(0, "lv.add.b.......187\nlv.add.h.......188\nlv.and . . . . . | 190")),
             std::string("```\nlv.add.b 187\nlv.add.h 188\nlv.and | 190\n```\n"));
    // Ranges of bits, sums that go on, a line to fill in, two dots of a range: nothing of this is a list.
    for (const char* text : {"31 . . . . 26 25 . . . . 21 20 . . . . 16 15 . . . . 11 10 . . . . 0", "x = 1, 2, 3, ........", "Name ........ Date ........ 2 copies",
                             "0..15 and 0...15 and wait ..... then 3"}) {
        CHECK_EQ(md_block(md_text(0, text)), std::string(text) + "\n");
    }
}

// ---- reading order (S4) --------------------------------------------------------------

namespace {

// A line of running text: `words` words of about five letters from x, each 5.5 points per letter. `seed`
// makes the words differ from line to line.
Line prose_line(float baseline, float x, int seed, int words = 6, float size = 10) {
    static const char* const vocabulary[] = {"alpha", "bravo", "cargo", "delta", "echoes", "forum", "gamma", "hotel", "index", "joker"};
    std::vector<std::pair<float, const char*>> placed;
    std::vector<std::string> keep;
    keep.reserve(static_cast<std::size_t>(words));
    float at = x;
    for (int k = 0; k < words; ++k) {
        keep.push_back(std::string(vocabulary[(seed * 3 + k * 7) % 10]) + std::to_string((seed + k) % 7));
        placed.emplace_back(at, nullptr);
        at += 5.5f * static_cast<float>(keep.back().size()) + 5.5f;
    }
    Line line;
    line.baseline = baseline;
    line.size = size;
    line.y0 = baseline - 7;
    line.y1 = baseline + 2;
    line.x0 = line.origin_x = x;
    float right = x;
    for (int k = 0; k < words; ++k) {
        if (k > 0) {
            line.text += ' ';
            line.space_begin.push_back(right);
            line.space_end.push_back(placed[static_cast<std::size_t>(k)].first);
            line.space_spans.push_back(placed[static_cast<std::size_t>(k)].first - right);
        }
        line.text += keep[static_cast<std::size_t>(k)];
        right = placed[static_cast<std::size_t>(k)].first + 5.5f * static_cast<float>(keep[static_cast<std::size_t>(k)].size());
    }
    line.x1 = right;
    return line;
}

Line with_text(Line line, std::string text) {
    line.text = std::move(text);
    return line;
}

// Two lines of one baseline stored as one: the line builder does that when a PDF stores the left column's line and the
// right column's line one after the other.
Line row_of_two(const Line& left, const Line& right) {
    Line line = left;
    line.gaps.push_back(static_cast<std::uint32_t>(line.text.size()));
    line.gap_begin.push_back(left.x1);
    line.gap_end.push_back(right.x0);
    line.space_begin.push_back(left.x1);
    line.space_end.push_back(right.x0);
    line.space_spans.push_back(right.x0 - left.x1);
    line.text += ' ';
    line.text += right.text;
    for (std::size_t k = 0; k < right.space_spans.size(); ++k) {
        line.space_begin.push_back(right.space_begin[k]);
        line.space_end.push_back(right.space_end[k]);
        line.space_spans.push_back(right.space_spans[k]);
    }
    line.x1 = right.x1;
    return line;
}

std::vector<std::string> line_texts(const std::vector<Line>& lines) {
    std::vector<std::string> out;
    for (const Line& l : lines) out.push_back(l.text);
    return out;
}

// n lines of a column, 12.5 points apart, from baseline `top`.
std::vector<Line> column_of(int n, float x, float top, int seed) {
    std::vector<Line> out;
    for (int i = 0; i < n; ++i) out.push_back(prose_line(top + 12.5f * static_cast<float>(i), x, seed + i));
    return out;
}

}  // namespace

TEST(order_keeps_two_columns_stored_column_by_column) {
    std::vector<Line> page = column_of(10, 72, 100, 0);
    for (Line& l : column_of(10, 330, 100, 40)) page.push_back(std::move(l));
    const std::vector<std::string> before = line_texts(page);
    OrderReport report;
    CHECK(!order_page(page, {}, report));
    CHECK(line_texts(page) == before);
    CHECK_EQ(report.pages, std::size_t{0});
}

TEST(order_keeps_a_page_of_one_column) {
    std::vector<Line> page = column_of(24, 72, 100, 0);
    for (std::size_t i = 10; i < page.size(); ++i) page[i].baseline += 8;   // a gap between two paragraphs
    for (Line& l : page) { l.y0 = l.baseline - 7; l.y1 = l.baseline + 2; }
    const std::vector<std::string> before = line_texts(page);
    OrderReport report;
    CHECK(!order_page(page, {}, report));
    CHECK(line_texts(page) == before);
}

TEST(order_reads_columns_stored_line_by_line) {
    // Left line, right line, left line, right line ...
    const std::vector<Line> left = column_of(10, 72, 100, 0), right = column_of(10, 330, 100, 40);
    std::vector<Line> page;
    for (std::size_t i = 0; i < 10; ++i) {
        page.push_back(left[i]);
        page.push_back(right[i]);
    }
    OrderReport report;
    CHECK(order_page(page, {}, report));
    REQUIRE(page.size() == 20);
    for (std::size_t i = 0; i < 10; ++i) {
        CHECK_EQ(page[i].text, left[i].text);
        CHECK_EQ(page[10 + i].text, right[i].text);
    }
    CHECK_EQ(report.pages, std::size_t{1});
}

TEST(order_cuts_a_line_that_holds_the_text_of_two_columns) {
    // The PDF stores the left line and the right line one after the other: one line with a wide gap.
    const std::vector<Line> left = column_of(10, 72, 100, 0), right = column_of(10, 330, 100, 40);
    std::vector<Line> page;
    for (std::size_t i = 0; i < 10; ++i) page.push_back(row_of_two(left[i], right[i]));
    OrderReport report;
    CHECK(order_page(page, {}, report));
    REQUIRE(page.size() == 20);
    for (std::size_t i = 0; i < 10; ++i) {
        CHECK_EQ(page[i].text, left[i].text);
        CHECK_EQ(page[10 + i].text, right[i].text);
        CHECK(page[i].gaps.empty());
        CHECK(page[i].x1 < 330);                   // the pieces are the columns
        CHECK(page[10 + i].x0 >= 330);
    }
    CHECK_EQ(report.lines_split, std::size_t{10});
}

TEST(order_does_not_cut_the_rows_of_a_table) {
    // Short cells in every row: a table, not two columns of text.
    std::vector<Line> page;
    for (int i = 0; i < 10; ++i) {
        page.push_back(placed_line(100 + 12.5f * static_cast<float>(i), {{72, "Supply"}, {330, "3.3"}, {360, "V"}}));
    }
    const std::vector<std::string> before = line_texts(page);
    OrderReport report;
    CHECK(!order_page(page, {}, report));
    CHECK(line_texts(page) == before);
}

TEST(order_leaves_a_table_stored_cell_by_cell) {
    // Cell lines of two columns that alternate: short cells are a table whatever the order says.
    std::vector<Line> page;
    for (int i = 0; i < 8; ++i) {
        page.push_back(placed_line(100 + 14.0f * static_cast<float>(i), {{72, "Name"}, {110, "of"}, {125, "pin"}}));
        page.push_back(placed_line(100 + 14.0f * static_cast<float>(i), {{330, "Input"}, {370, "or"}}));
    }
    // Same baseline twice: the PDF stores them as two lines (the second jumps back); here they are separate lines.
    const std::vector<std::string> before = line_texts(page);
    OrderReport report;
    CHECK(!order_page(page, {}, report));
    CHECK(line_texts(page) == before);
}

TEST(order_makes_no_change_that_no_rule_explains) {
    // Two blocks whose lines the PDF stores one after the other in turn, with no columns to explain it:
    // lines 0 and 2 stand together at the top, lines 1 and 3 together below. Nothing here is "clearly wrong".
    std::vector<Line> page;
    page.push_back(prose_line(100, 72, 1));
    page.push_back(prose_line(200, 72, 2));
    page.push_back(prose_line(112.5f, 72, 3));
    page.push_back(prose_line(212.5f, 72, 4));
    page.push_back(prose_line(300, 72, 5));
    page.push_back(prose_line(312.5f, 72, 6));
    const std::vector<std::string> before = line_texts(page);
    OrderReport report;
    CHECK(!order_page(page, {}, report));
    CHECK(line_texts(page) == before);
}

TEST(order_leaves_right_to_left_text_as_it_is) {
    const std::vector<Line> left = column_of(10, 72, 100, 0), right = column_of(10, 330, 100, 40);
    std::vector<Line> page;
    for (std::size_t i = 0; i < 10; ++i) {
        page.push_back(with_text(left[i], "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D " + left[i].text));
        page.push_back(with_text(right[i], "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D " + right[i].text));
    }
    const std::vector<std::string> before = line_texts(page);
    OrderReport report;
    CHECK(!order_page(page, {}, report));
    CHECK(line_texts(page) == before);
}

TEST(order_leaves_text_read_by_ocr_as_it_is) {
    const std::vector<Line> left = column_of(10, 72, 100, 0), right = column_of(10, 330, 100, 40);
    std::vector<Line> page;
    for (std::size_t i = 0; i < 10; ++i) {
        page.push_back(left[i]);
        page.push_back(right[i]);
    }
    page[3].ocr = Line::Ocr::Page;
    const std::vector<std::string> before = line_texts(page);
    OrderReport report;
    CHECK(!order_page(page, {}, report));
    CHECK(line_texts(page) == before);
}

TEST(order_puts_a_block_stored_out_of_its_place_where_it_stands) {
    // A caption of three lines stored last, set between two paragraphs.
    std::vector<Line> page = column_of(8, 72, 100, 0);
    page.back().text += ".";
    std::vector<Line> second = column_of(8, 72, 100 + 12.5f * 8 + 60, 20);
    std::vector<Line> caption = column_of(3, 72, 100 + 12.5f * 8 + 14, 60);
    for (Line& l : caption) { l.size = 8.5f; l.y0 = l.baseline - 6; l.y1 = l.baseline + 2; }
    for (const Line& l : second) page.push_back(l);
    for (const Line& l : caption) page.push_back(l);
    OrderReport report;
    CHECK(order_page(page, {}, report));
    REQUIRE(page.size() == 19);
    CHECK_EQ(page[8].text, caption[0].text);
    CHECK_EQ(page[10].text, caption[2].text);
    CHECK_EQ(page[11].text, second[0].text);
}

TEST(order_reads_a_box_in_the_middle_of_a_sentence_after_the_paragraph) {
    // A paragraph of 8 lines; after its 3rd a framed box of two lines stands; the sentence goes on below it.
    std::vector<Line> page = column_of(3, 72, 100, 0);
    page.back().text += " and the";                 // no full stop: the sentence goes on
    std::vector<Line> box = column_of(2, 80, 100 + 12.5f * 3 + 14, 50);
    for (Line& l : box) l.x1 = 280;
    std::vector<Line> rest = column_of(5, 72, 100 + 12.5f * 3 + 14 + 12.5f * 2 + 14, 20);
    rest.front().text = "next " + rest.front().text;   // lower case: the sentence goes on
    page.insert(page.end(), box.begin(), box.end());
    page.insert(page.end(), rest.begin(), rest.end());
    const Box frame{74, 141, 290, 173};
    OrderOptions options;
    options.frames = std::span<const Box>(&frame, 1);
    OrderReport report;
    CHECK(order_page(page, options, report));
    REQUIRE(page.size() == 10);
    CHECK_EQ(page[3].text, rest[0].text);            // the paragraph goes on
    CHECK(page[3].joined);                           // ... and is one paragraph
    CHECK_EQ(page[8].text, box[0].text);             // the box after it
    CHECK_EQ(page[9].text, box[1].text);

    // The same without a frame: a pull quote in large letters is read after the paragraph too.
    std::vector<Line> quoted = column_of(3, 72, 100, 0);
    quoted.back().text += " and the";
    std::vector<Line> quote = column_of(2, 80, 100 + 12.5f * 3 + 20, 50);
    for (Line& l : quote) { l.size = 15; l.y0 = l.baseline - 11; l.y1 = l.baseline + 3; }
    quote[1].baseline += 6;
    quote[1].y0 += 6;
    quote[1].y1 += 6;
    std::vector<Line> rest_q = column_of(5, 72, 210, 20);
    rest_q.front().text = "next " + rest_q.front().text;
    quoted.insert(quoted.end(), quote.begin(), quote.end());
    quoted.insert(quoted.end(), rest_q.begin(), rest_q.end());
    OrderReport second;
    CHECK(order_page(quoted, {}, second));
    CHECK_EQ(quoted[3].text, rest_q[0].text);
    CHECK_EQ(quoted[8].text, quote[0].text);

    // A box between two sentences stays where it is: it may as well stand between two paragraphs.
    std::vector<Line> between = column_of(3, 72, 100, 0);
    between.back().text += " done.";
    between.insert(between.end(), box.begin(), box.end());
    between.insert(between.end(), rest.begin(), rest.end());
    OrderReport third;
    CHECK(!order_page(between, options, third));
}

TEST(order_reads_notes_in_the_margin_after_the_paragraph_beside_them) {
    // Three paragraphs of four lines in a wide column and a note beside each, small and narrow. The PDF stores the
    // paragraphs, then the notes.
    std::vector<Line> page;
    std::vector<Line> notes;
    for (int p = 0; p < 3; ++p) {
        const float top = 100 + 80.0f * static_cast<float>(p);
        for (Line& l : column_of(4, 72, top, p * 10)) page.push_back(std::move(l));
        std::vector<Line> note = column_of(2, 440, top, 70 + p * 10);
        for (Line& l : note) {
            l.size = 8;
            l.text = l.text.substr(0, l.text.find(' ', 14));
            l.x1 = l.x0 + 5.0f * static_cast<float>(l.text.size());
            l.y0 = l.baseline - 6;
            l.y1 = l.baseline + 2;
            notes.push_back(l);
        }
    }
    for (const Line& n : notes) page.push_back(n);
    OrderReport report;
    CHECK(order_page(page, {}, report));
    REQUIRE(page.size() == 18);
    CHECK_EQ(page[4].text, notes[0].text);
    CHECK_EQ(page[5].text, notes[1].text);
    CHECK_EQ(page[10].text, notes[2].text);
    CHECK_EQ(page[16].text, notes[4].text);
}

TEST(order_reads_footnotes_last_on_a_page_of_columns) {
    // Two columns; the first column ends with a footnote, which the PDF stores before the second column.
    std::vector<std::vector<Line>> pages(1);
    std::vector<Line>& page = pages[0];
    for (Line& l : column_of(10, 72, 100, 0)) page.push_back(std::move(l));
    std::vector<Line> notes;
    for (int i = 0; i < 3; ++i) {
        Line n = prose_line(640 + 9.0f * static_cast<float>(i), 72, 90 + i, 5, 7);
        n.y0 = n.baseline - 5;
        n.y1 = n.baseline + 1.5f;
        notes.push_back(n);
        page.push_back(n);
    }
    for (Line& l : column_of(10, 330, 100, 40)) page.push_back(std::move(l));
    const std::vector<float> heights{792};
    const StyleSheet sheet = build_style_sheet(pages, heights, {}, Producer::Unknown);
    REQUIRE(sheet.role_of(page[10]) == Role::Footnote);
    OrderOptions options;
    options.styles = &sheet;
    options.page_height = 792;
    OrderReport report;
    CHECK(order_page(page, options, report));
    REQUIRE(page.size() == 23);
    CHECK_EQ(page[10].text, column_of(10, 330, 100, 40)[0].text);   // the second column follows the first
    CHECK_EQ(page[20].text, notes[0].text);                          // the footnotes close the page
    CHECK_EQ(page[22].text, notes[2].text);
}

TEST(order_keeps_the_labels_of_a_diagram_where_the_pdf_has_them) {
    // A drawing with its labels in an odd order, and a figure mark: none of it is moved.
    std::vector<Line> page = column_of(6, 72, 100, 0);
    Line mark;
    mark.figure = 1;
    mark.x0 = 100;
    mark.x1 = 300;
    mark.y0 = 200;
    mark.y1 = 300;
    page.push_back(mark);
    page.push_back(placed_line(290, {{110, "Output"}, {150, "stage"}}));
    page.push_back(placed_line(210, {{110, "Input"}, {150, "stage"}}));
    page.push_back(placed_line(250, {{110, "Clock"}, {150, "tree"}}));
    for (Line& l : column_of(6, 72, 330, 20)) page.push_back(std::move(l));
    const std::vector<std::string> before = line_texts(page);
    OrderReport report;
    CHECK(!order_page(page, {}, report));
    CHECK(line_texts(page) == before);
}

TEST(sections_a_line_that_goes_on_below_a_moved_box_is_the_same_paragraph) {
    std::vector<Line> lines;
    lines.push_back(make_line(0, "The clock tree decides how much of the", 100));
    lines.push_back(make_line(0, "supply budget is left for the load and", 112.5f));
    lines.push_back(make_line(0, "the rest goes to the output stage.", 195));
    const float pitch = typical_line_pitch(lines);
    CHECK_EQ(build_paragraphs(lines, pitch).size(), std::size_t{2});   // the gap starts a paragraph
    lines[2].joined = true;
    CHECK_EQ(build_paragraphs(lines, pitch).size(), std::size_t{1});
}

TEST(order_keeps_the_pdf_order_where_only_a_small_block_is_off) {
    // A heading of one line stored after its paragraph, and an icon from a symbol font stored first: small things the
    // PDF has in an odd place are not a reason to read the page in another order.
    std::vector<Line> page;
    Line icon = placed_line(100, {{40, "\xEF\x82\xA9"}});
    page.push_back(icon);
    for (Line& l : column_of(4, 72, 140, 0)) page.push_back(std::move(l));
    for (Line& l : column_of(4, 72, 230, 20)) page.push_back(std::move(l));
    page.push_back(placed_line(112, {{72, "Heading", }}, 12));   // above the paragraph, stored last
    const std::vector<std::string> before = line_texts(page);
    OrderReport report;
    CHECK(!order_page(page, {}, report));
    CHECK(line_texts(page) == before);
}

TEST(order_leaves_an_icon_at_the_line_before_it) {
    // Columns stored line by line, and a sign from a symbol font in the margin stored in the middle of them: it is no
    // column of its own, it stays at the line before it.
    const std::vector<Line> left = column_of(10, 72, 100, 0), right = column_of(10, 330, 100, 40);
    Line icon = placed_line(150, {{40, "\xEF\x82\xA9"}});
    std::vector<Line> page;
    for (std::size_t i = 0; i < 10; ++i) {
        page.push_back(left[i]);
        page.push_back(right[i]);
        if (i == 3) page.push_back(icon);
    }
    OrderReport report;
    CHECK(order_page(page, {}, report));
    REQUIRE(page.size() == 21);
    CHECK_EQ(page[0].text, left[0].text);
    CHECK_EQ(page[9].text, left[9].text);
    CHECK_EQ(page[13].text, right[3].text);
    CHECK_EQ(page[14].text, icon.text);
}

TEST(end_to_end_a_page_is_read_in_reading_order_when_the_pdf_stores_it_otherwise) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "reading_order.pdf";
    options.output_dir = fresh_temp_dir("reading_order_auto");
    options.ocr = OcrMode::Off;
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->order.pages, std::size_t{2});
    const std::string text = read_file(options.output_dir / "sections/0001-page-1.md");
    // Page 1: two columns stored line by line: each column is read to its end.
    CHECK(text.contains("every ten milliseconds and reports the value"));
    CHECK(text.contains("filtered before the converter reads it"));
    // Page 2: the note is read after the paragraph it stood in, which goes on below it as one paragraph.
    const std::string second = read_file(options.output_dir / "sections/0002-page-2.md");
    const std::size_t end_of_paragraph = second.find("After that the controller waits for the host.");
    const std::size_t note = second.find("Note on the limits");
    CHECK(end_of_paragraph != std::string::npos);
    CHECK(note != std::string::npos);
    CHECK(note > end_of_paragraph);
    CHECK(second.contains("reported to the host and, when it lasts for more than the filter time, switches"));
    CHECK(read_file(options.output_dir / "document.md").contains("2 pages read in reading order"));

    // --order stored: the order of the PDF, and no note about it.
    ConvertOptions stored = options;
    stored.output_dir = fresh_temp_dir("reading_order_stored");
    stored.order = OrderMode::Stored;
    const auto kept = convert(stored);
    REQUIRE(kept.has_value());
    CHECK_EQ(kept->order.pages, std::size_t{0});
    CHECK(!read_file(stored.output_dir / "sections/0001-page-1.md").contains("every ten milliseconds and reports the value"));
    CHECK(!read_file(stored.output_dir / "document.md").contains("read in reading order"));
}

// ---- end to end (needs the PDF library and tests/data) -----------------------

std::string all_section_text(const fs::path& dir) {
    std::string all;
    for (const auto& entry : fs::directory_iterator(dir / "sections")) all += read_file(entry.path());
    return all;
}

std::vector<std::string> texts(const std::vector<Line>& lines) {
    std::vector<std::string> out;
    for (const Line& line : lines) out.push_back(line.text);
    return out;
}

TEST(reader_turns_pages_whose_text_runs_sideways) {
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "sideways.pdf");
    REQUIRE(doc.has_value());
    REQUIRE(doc->page_count() == 4);
    const auto lines_of = [&](int index) -> std::vector<std::string> {
        const auto page = doc->read_page(index);
        return page.has_value() ? texts(build_lines(*page)) : std::vector<std::string>{};
    };
    // 1. A table printed sideways on a portrait page: read, not skipped.
    const auto first = doc->read_page(0);
    REQUIRE(first.has_value());
    CHECK_EQ(first->skipped_rotated, std::size_t{0});
    CHECK_EQ(first->turned, 3);
    CHECK(first->width > first->height);   // read as the landscape page it is
    const std::vector<std::string> table = {"Pin table printed sideways",
                                            "Ball A1 is GPIO0 and its supply is NVCC_GPIO",
                                            "Ball A2 is GPIO1 and its supply is NVCC_GPIO",
                                            "Ball A3 is GPIO2 and its supply is NVCC_GPIO"};
    REQUIRE(lines_of(0) == table);
    // 2. /Rotate 90 over upright content: turned back, lines in reading order.
    const std::vector<std::string> turned = {"First line of the turned page.", "Second line of the turned page."};
    REQUIRE(lines_of(1) == turned);
    // 3. Upside down.
    const std::vector<std::string> upside = {"Upside down first line.", "Upside down second line."};
    REQUIRE(lines_of(2) == upside);
    // 4. Upright page: only the vertical label is rotated text.
    const auto last = doc->read_page(3);
    REQUIRE(last.has_value());
    CHECK_EQ(last->turned, 0);
    CHECK_EQ(last->skipped_rotated, std::size_t{9});   // "SIDE LABEL" without its space
    CHECK_EQ(lines_of(3).size(), std::size_t{4});
}

TEST(reader_leaves_out_what_a_cropped_picture_cuts_away) {
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "hidden_text.pdf");
    REQUIRE(doc.has_value());
    const auto lines_of = [](const PageText& page) { return texts(build_lines(page)); };
    using Lines = std::vector<std::string>;

    // Page 1: a cropped figure that still holds the whole page of an older version. A label that the crop cuts
    // only in part stays whole. So does text that no crop cuts away: under a frame of the page itself, over the
    // edge of the page and below it.
    const auto first = doc->read_page(0);
    REQUIRE(first.has_value());
    CHECK(lines_of(*first) == Lines({"Materials 2024", "The limit is 32 A.", "Corrosion rate",
                                     "A label that the crop cuts in two parts", "Figure 1. The corrosion rate.",
                                     "Inside the frame.", "Cut away by the frame.",
                                     "This line runs over the right edge of the page.", "draft_5275.indd 1"}));
    CHECK_EQ(first->skipped_hidden, std::size_t{28 + 36 + 36});

    // Page 2 shows no text at all: there the text itself lies in the wrong place, and it is kept.
    const auto second = doc->read_page(1);
    REQUIRE(second.has_value());
    CHECK(lines_of(*second) == Lines({"The text layer of this page lies above its frame."}));
    CHECK_EQ(second->skipped_hidden, std::size_t{0});

    // Page 3: a font that says that its letters lie far away, where they do not.
    const auto third = doc->read_page(2);
    REQUIRE(third.has_value());
    CHECK_EQ(std::ranges::count(third->glyphs, U'A', &Glyph::cp), 4);   // "A line above." and "AAA"
    CHECK_EQ(third->skipped_hidden, std::size_t{0});

    // Pages 4 and 5: turned by /Rotate. The form that holds the whole page is no cropped picture.
    const auto fourth = doc->read_page(3);
    REQUIRE(fourth.has_value());
    CHECK(lines_of(*fourth) == Lines({"A wide page.", "On the right side of a wide page."}));
    CHECK_EQ(fourth->skipped_hidden, std::size_t{23});   // "An older version beside it."
    const auto fifth = doc->read_page(4);
    REQUIRE(fifth.has_value());
    CHECK(lines_of(*fifth) == Lines({"The interval is 60 seconds, and the box records", "all channels."}));
    CHECK_EQ(fifth->skipped_hidden, std::size_t{0});
}

TEST(reader_keeps_the_space_behind_a_letter_that_leans_over_it) {
    // "of study" in italics, without a space character: the f leans over the gap. Three times the next shape
    // follows as close, and there is no space: in Hindi, behind an accent set by itself, and where it is set back
    // to the left (an index below an index).
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "leaning_letters.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(0);
    REQUIRE(page.has_value());
    CHECK(texts(build_lines(*page)) ==
          std::vector<std::string>({"of study", "\u0915\u0916\u0917\u0918\u091A\u091B\u091C", "Jo\u00B4zef", "gfz"}));
}

TEST(signs_a_sign_is_written_only_when_the_picture_is_certain) {
    // Said to be a "6", and it shows a plus-minus sign.
    CHECK(signs::judge({{U'\u00B1', 0.81f}, {U'\u2021', 0.18f}, {U'6', 0.01f}}, U'6').sign == U'\u00B1');
    CHECK(signs::judge({{U'\u00B1', 0.79f}, {U'\u2021', 0.20f}, {U'6', 0.01f}}, U'6').sign == 0);
    CHECK(signs::judge({{U'\u00B1', 0.90f}, {U'6', 0.10f}}, U'6').sign == 0);   // it can still be a 6
    // Without a code there is nothing to doubt: a little less is enough.
    CHECK(signs::judge({{U'\u00B1', 0.61f}, {U'\u2021', 0.39f}}, 0).sign == U'\u00B1');
    CHECK(signs::judge({{U'\u00B1', 0.59f}, {U'\u2021', 0.41f}}, 0).sign == 0);
    // Only signs are written, no letters and nothing that the network does not know.
    CHECK(signs::judge({{U'a', 0.99f}, {U'6', 0.01f}}, U'6').sign == 0);
    CHECK(signs::judge({{0, 0.99f}, {U'6', 0.01f}}, U'6').sign == 0);
    // A character that the network has never seen: the PDF is believed.
    CHECK(signs::judge({{U'\u00B1', 0.99f}, {U'6', 0.01f}}, U'\u20B9').sign == 0);
}

TEST(signs_characters_that_look_alike_are_never_taken_for_each_other) {
    CHECK(signs::judge({{U'\u2212', 0.97f}, {U'-', 0.03f}}, U'-').sign == 0);
    CHECK(signs::judge({{U'\u00D7', 0.99f}, {U'x', 0.01f}}, U'x').sign == 0);
    CHECK(signs::judge({{U'\u03C4', 0.99f}, {U't', 0.01f}}, U't').sign == 0);
    // One code for characters that are drawn the same: a micro sign is a mu, a dot of mathematics a middle dot.
    CHECK(signs::judge({{U'\u03BC', 0.99f}, {U'\u00B7', 0.01f}}, U'\u00B5').sign == 0);
    CHECK(signs::judge({{U'\u03BC', 0.01f}, {U'\u00B7', 0.99f}}, U'\u22C5').sign == 0);
    CHECK(signs::judge({{U'\u03BC', 0.01f}, {U'\u00B1', 0.99f}}, U'\u00B5').sign == U'\u00B1');
}

TEST(signs_no_character_is_changed_into_one_that_is_drawn_like_it) {
    constexpr std::pair<char32_t, char32_t> kPairs[] = {
        {U'1', U'['}, {U'l', U']'}, {U'O', U'°'}, {U'Q', U'°'}, {U'—', U'−'}, {U'_', U'~'}, {U'’', U'′'}, {U',', U'′'},
        {U'”', U'″'}, {U'.', U'•'}, {U'C', U'('}, {U'X', U'×'}, {U'X', U'χ'}, {U'K', U'κ'}, {U'‹', U'<'}, {U'<', U'⟨'},
        {U'>', U'⟩'}, {U'›', U'>'}, {U'v', U'υ'}, {U'w', U'ω'}, {U'Y', U'γ'}, {U'n', U'η'}, {U'Φ', U'φ'}, {U'Θ', U'θ'},
        {U'ε', U'∈'}, {U'B', U'β'}};
    for (const auto& [said, seen] : kPairs) {
        CHECK_EQ(static_cast<unsigned>(signs::judge({{said, 0.005f}, {seen, 0.995f}}, said).sign), 0u);
        CHECK(signs::judge({{U'5', 0.005f}, {said, 0.0f}, {seen, 0.995f}}, U'5').sign != 0);   // ... but any other is
    }
}
TEST(signs_a_dash_or_a_prime_need_not_be_told_from_its_family) {
    // "59-UTR" is 5'-UTR: a prime for certain, or an apostrophe.
    CHECK(signs::judge({{U'\u2019', 0.46f}, {U'\u2032', 0.40f}, {U'\'', 0.13f}, {U'9', 0.01f}}, U'9').sign == U'\u2032');
    CHECK(signs::judge({{U'\u2212', 0.65f}, {U'\u2014', 0.28f}, {U'-', 0.06f}, {U'e', 0.01f}}, U'e').sign == U'\u2212');
    // The sign itself must have a good part of it.
    CHECK(signs::judge({{U'\u2019', 0.79f}, {U'\u2032', 0.20f}, {U'9', 0.01f}}, U'9').sign == 0);
}

TEST(signs_a_greek_letter_on_the_key_of_the_font_symbol_needs_less) {
    // Such codes come from the font Symbol: it has a delta where other fonts have a "d", a nu for "n" (it looks like
    // a "v"), a kappa for "k".
    CHECK(signs::judge({{U'\u03B4', 0.29f}, {U'\u00F4', 0.40f}, {U'\u00F2', 0.30f}, {U'd', 0.01f}}, U'd').sign == U'\u03B4');
    CHECK(signs::judge({{U'v', 0.88f}, {U'\u03C5', 0.11f}, {U'n', 0.01f}}, U'n').sign == U'\u03BD');
    CHECK(signs::judge({{U'\u03BA', 0.93f}, {U'x', 0.06f}, {U'k', 0.01f}}, U'k').sign == U'\u03BA');
    CHECK(signs::judge({{U'\u03B4', 0.24f}, {U'\u00F4', 0.45f}, {U'\u00F2', 0.30f}, {U'd', 0.01f}}, U'd').sign == 0);
    CHECK(signs::judge({{U'\u03B4', 0.40f}, {U'\u00F4', 0.57f}, {U'd', 0.03f}}, U'd').sign == 0);   // it can be a "d"
    CHECK(signs::judge({{U'\u03B4', 0.29f}, {U'\u00F4', 0.70f}, {U'8', 0.01f}}, U'8').sign == 0);
    // Only for letters: in Symbol the code of a pound sign is "less or equal".
    CHECK(signs::judge({{U'\u2264', 0.70f}, {U'\u00F4', 0.29f}, {U'\u00A3', 0.01f}}, U'\u00A3').sign == 0);
}

TEST(signs_a_small_capital_is_the_letter_that_the_pdf_says) {
    // In small capitals an "e" is drawn as a small "E", which looks like an epsilon.
    const signs::Reading e = signs::judge({{U'E', 0.60f}, {U'\u03B5', 0.39f}, {U'e', 0.01f}}, U'e');
    CHECK(e.sign == 0);
    CHECK(e.letter);
}

TEST(signs_a_letter_that_is_what_the_pdf_says_is_told) {
    CHECK(signs::judge({{U'g', 0.51f}, {U'9', 0.49f}}, U'g').letter);
    CHECK(!signs::judge({{U'g', 0.20f}, {U'q', 0.80f}}, U'g').letter);
    // One that a sign looks like proves nothing: a circle is an "o" or a degree sign.
    CHECK(!signs::judge({{U'o', 0.99f}, {U'g', 0.01f}}, U'o').letter);
    // Without a code: any clear letter.
    CHECK(signs::judge({{U'g', 0.51f}, {U'\u00B1', 0.49f}}, 0).letter);
    CHECK(!signs::judge({{U'o', 0.99f}, {U'g', 0.01f}}, 0).letter);
    CHECK(!signs::judge({{U'g', 0.49f}, {U'q', 0.26f}, {U'\u00B1', 0.25f}}, 0).letter);
}

TEST(signs_the_network_knows_every_sign_that_may_be_written) {
    const signs::Likely likely = signs::look(signs::Picture{});
    float sum = 0;
    for (const auto& [character, p] : likely) sum += p;
    CHECK(std::fabs(sum - 1.0f) < 1e-4f);
    for (const char32_t sign : signs::kSigns) {
        CHECK(std::ranges::any_of(likely, [&](const auto& l) { return l.first == sign; }));
    }
}

TEST(reader_reads_signs_that_the_pdf_stores_wrongly) {
    // A plus-minus sign as "6", a mu as "m", a minus sign as "2", a degree sign without a code; "less or equal" and
    // "greater or equal" under the same broken code: each is read from its shape. A 6, 2 or m of the text stays.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "wrong_signs.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(0);
    REQUIRE(page.has_value());
    const std::vector<std::string> lines = texts(build_lines(*page));
    REQUIRE(lines.size() == 4);
    CHECK_EQ(lines[0], "5.0 \u00B1 0.3 \u03BCm at 20 \u00B0C");
    CHECK_EQ(lines[1], "p \u2264 0.05, q \u2265 0.1, from \u22128 to 26 m");
    const SignChanges changes{{{U'6', U'\u00B1'}, 1}, {{U'm', U'\u03BC'}, 1}, {{U'2', U'\u2212'}, 1},
                              {{U'\0', U'\u00B0'}, 1}, {{U'\0', U'\u2264'}, 1}, {{U'\0', U'\u2265'}, 1}};
    CHECK(page->signs == changes);
}

TEST(reader_changes_nothing_in_a_font_of_text) {
    // A plus-minus sign that the PDF calls "6" stays where its font has a digit that is right, also on a page that
    // does not show that digit; Greek letters that it calls Latin ones stay where the page shows 20 of them.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "wrong_signs.pdf");
    REQUIRE(doc.has_value());
    const auto first = doc->read_page(0), second = doc->read_page(1), third = doc->read_page(2);
    REQUIRE(first.has_value() && second.has_value() && third.has_value());
    CHECK_EQ(texts(build_lines(*first)).at(2), "67");
    CHECK_EQ(texts(build_lines(*second)).at(0), "abcdefghiklmnopqrstu");
    CHECK_EQ(texts(build_lines(*third)).at(0), "6");
}

TEST(reader_counts_characters_without_a_code_that_it_cannot_read) {
    // The "k" of "week" has no code, and it is no sign. The space without a code shows nothing: it is not counted.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "wrong_signs.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(0);
    REQUIRE(page.has_value());
    CHECK_EQ(texts(build_lines(*page)).at(3), "one wee later");
    CHECK_EQ(page->unread, std::size_t{1});
}

TEST(reader_believes_a_font_that_shows_a_word) {
    // "toxic" in a decorative font: its "t" looks like a dagger, and a sign looks like each other letter too, so no
    // letter proves that this is a font of text. The word does.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "sign_fonts.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(0);
    REQUIRE(page.has_value());
    CHECK_EQ(texts(build_lines(*page)).at(0), "toxic");
}

TEST(reader_takes_signs_side_by_side_for_no_word) {
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "sign_fonts.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(1);
    REQUIRE(page.has_value());
    const std::vector<std::string> lines = texts(build_lines(*page));
    REQUIRE(lines.size() == 4);
    CHECK_EQ(lines[1], "\u00B1\u00B1\u00B1");            // the same letter three times: "666"
    CHECK_EQ(lines[2], "\u00B1m\u00D7");                 // of two fonts
    CHECK_EQ(lines[3], "\u00B1\u00B0\u00D7\u00B0\u00B1");   // with characters between them that have no code
}

TEST(reader_learns_nothing_from_a_sign_that_is_not_drawn) {
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "sign_fonts.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(1);
    REQUIRE(page.has_value());
    CHECK_EQ(texts(build_lines(*page)).at(0), "6 or \u00B1");
}

TEST(reader_reads_a_private_code_only_as_the_font_symbol_has_it) {
    // Word writes the characters of Symbol as U+F000 and their code. 20 of them on a page are no text either.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "sign_fonts.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(2);
    REQUIRE(page.has_value());
    const std::vector<std::string> lines = texts(build_lines(*page));
    REQUIRE(lines.size() == 2);
    CHECK_EQ(lines[0], "αβχδεφγηικλμνπθρστυω");
    // A picture of another sign, a part of a bracket, and a sign under a code that has nothing to do with Symbol.
    CHECK_EQ(lines[1], "\uF0B1 \u00B1 \uF8EB \uE03D");
}

TEST(reader_leaves_a_glyph_that_stands_for_two_characters) {
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "sign_fonts.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(3);
    REQUIRE(page.has_value());
    CHECK_EQ(texts(build_lines(*page)).at(0), "a 6\u0338 b");
}

TEST(reader_finds_the_picture_of_a_sign_however_it_is_drawn) {
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "sign_fonts.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(4);
    REQUIRE(page.has_value());
    const std::vector<std::string> lines = texts(build_lines(*page));
    REQUIRE(lines.size() == 4);
    CHECK_EQ(lines[0], "o\u2264");   // one code, but another shape
    CHECK_EQ(lines[1], "\u2265");    // stored as U+0085: no code
    CHECK_EQ(lines[2], "\u00B1");    // at double size
    CHECK_EQ(lines[3], "6 6");       // a picture of 8 million points is not made
}

TEST(reader_takes_twenty_characters_for_text_not_less) {
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "sign_fonts.pdf");
    REQUIRE(doc.has_value());
    const auto less = doc->read_page(5), twenty = doc->read_page(6);
    REQUIRE(less.has_value() && twenty.has_value());
    // An iota can be an "i", a tau a "t": they look alike.
    CHECK_EQ(texts(build_lines(*less)).at(0), "α β χ δ ε φ γ η i κ λ μ ν π θ ρ σ t υ");
    CHECK_EQ(texts(build_lines(*twenty)).at(0), "a b c d e f g h i k l m n p q r s t u w");
}

TEST(reader_stops_to_look_for_signs_on_a_page_made_to_be_slow) {
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "sign_fonts.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(7);
    REQUIRE(page.has_value());
    const std::size_t read = page->signs.at({U'\0', U'°'});
    CHECK(read > 1900);
    CHECK(page->unread > 0);
    CHECK_EQ(read + page->unread, std::size_t{2100});
}

TEST(reader_reads_a_sign_only_where_it_sees_all_of_it) {
    // An equals sign from a font that says nothing about its characters, and a dash of two font sizes: no minus sign.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "wrong_signs.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(3);
    REQUIRE(page.has_value());
    const std::vector<std::string> lines = texts(build_lines(*page));
    REQUIRE(lines.size() == 6);
    CHECK_EQ(lines[0], "a = b");
    CHECK_EQ(lines[1], "c d");
    CHECK_EQ(page->unmapped, std::size_t{0});   // the equals sign has its right code now
    CHECK_EQ(page->unread, std::size_t{1});     // the dash; not the hyphen at the end of a line, which PDFium gives a code of its own
    CHECK_EQ(lines[4], "for exam-");
    // An equals sign of two font sizes is none: the picture shows a part of it.
    const auto fifth = doc->read_page(4);
    REQUIRE(fifth.has_value());
    CHECK_EQ(texts(build_lines(*fifth)).at(2), "e f");
}

TEST(reader_takes_a_private_code_for_no_code) {
    // Fonts of signs use codes that mean nothing outside of them (U+F0B1 for a plus-minus sign). A character with such
    // a code that is no sign stays in the text as it is, so it is not counted as missing.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "wrong_signs.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(4);
    REQUIRE(page.has_value());
    CHECK_EQ(texts(build_lines(*page)).at(1), "c \u00B1 d \uF0A7");
    CHECK(page->signs == (SignChanges{{{U'\0', U'\u00B1'}, 1}, {{U'6', U'\u00B1'}, 1}, {{U'3', U'\u00D7'}, 1}}));
    CHECK_EQ(page->unread, std::size_t{1});   // the long equals sign of line 3
}

TEST(reader_judges_each_sign_by_its_own_picture) {
    // "Less or equal" and "greater or equal" of one font, both stored as "5" and equally large.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "wrong_signs.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(3);
    REQUIRE(page.has_value());
    CHECK_EQ(texts(build_lines(*page)).at(2), "p \u2264 1, q \u2265 2");
    // Two signs side by side: the second is no part of the first.
    const auto fifth = doc->read_page(4);
    REQUIRE(fifth.has_value());
    CHECK_EQ(texts(build_lines(*fifth)).at(0), "a \u00B1\u00D7 b");
}

TEST(reader_changes_no_sign_that_has_a_text_of_its_own_or_is_left_out) {
    // A plus-minus sign for which the PDF gives the text "6" (/ActualText); another one in rotated text, which is not
    // in the text of the page: neither is counted.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "wrong_signs.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(3);
    REQUIRE(page.has_value());
    CHECK_EQ(texts(build_lines(*page)).at(3), "5 6");
    CHECK(!page->signs.contains({U'6', U'\u00B1'}));
    CHECK_EQ(page->skipped_rotated, std::size_t{1});
}

TEST(reader_gives_the_characters_of_a_page_with_their_pictures) {
    // For the training of the network: what the PDF says, unchanged, with a picture for the first character of a kind
    // and for each one without a code.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "wrong_signs.pdf");
    REQUIRE(doc.has_value());
    const auto characters = doc->drawn_characters(0);
    REQUIRE(characters.has_value());
    std::u32string codes;
    std::string with_picture;
    for (const DrawnCharacter& c : *characters) {
        codes += c.code == 0 ? U'?' : c.code;
        with_picture += c.picture.has_value() ? 'x' : '.';
    }
    CHECK(codes == U"5.060.3mmat20?Cp?0.05,q?0.1,from28to26m67onewee??later");
    CHECK_EQ(with_picture.substr(0, 14), "xxxx..xxxxxx.x");
    CHECK_EQ(with_picture.substr(codes.find(U"??"), 2), "x.");   // the "k", and a space: nothing to see
    CHECK_EQ(with_picture[codes.find(U"p?") + 1], 'x');
    CHECK_EQ(with_picture[codes.find(U"q?") + 1], 'x');   // another sign without a code, in the same box
    CHECK_EQ(characters->at(0).font, "Times-Roman");
    CHECK_EQ(characters->at(3).font, "Symbol");
    const auto plus_minus = signs::read(characters->at(3).picture.value_or(signs::Picture{}), U'6');
    CHECK(plus_minus.sign == U'\u00B1');
    const auto fourth = doc->drawn_characters(3);
    REQUIRE(fourth.has_value());
    CHECK(std::ranges::contains(*fourth, U'-', &DrawnCharacter::code));   // the hyphen at the end of a line
}

TEST(reader_gives_the_size_of_a_rotated_page_as_shown) {
    // lowlevel.pdf page 2 is 792 points wide and 612 high, with /Rotate 90: shown upright, 612 wide and 792 high.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "lowlevel.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(1);
    REQUIRE(page.has_value());
    CHECK(std::fabs(page->width - 612.0f) < 0.5f && std::fabs(page->height - 792.0f) < 0.5f);
    CHECK_EQ(page->turned, 0);
}

TEST(a_picture_at_the_right_side_of_a_turned_page_is_whole) {
    // turned_page.pdf is stored 612 points wide and shown 792 wide; the picture goes from 500 to 740.
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "turned_page.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(0);
    REQUIRE(page.has_value());
    CHECK(std::fabs(page->width - 792.0f) < 0.5f && std::fabs(page->height - 612.0f) < 0.5f);
    REQUIRE(page->images.size() == 1);
    CHECK(std::fabs(page->images[0].x0 - 500.0f) < 0.5f && std::fabs(page->images[0].x1 - 740.0f) < 0.5f);
}

TEST(reader_gives_upright_text_in_reading_order) {
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "lowlevel.pdf");
    REQUIRE(doc.has_value());
    REQUIRE(doc->page_count() == 4);

    // Page 1: every special case on one page. The vertical label and the
    // diagonal "DRAFT" watermark are left out, letter by letter.
    const auto first = doc->read_page(0);
    REQUIRE(first.has_value());
    CHECK_EQ(first->skipped_rotated, std::size_t{22});
    const std::vector<Line> lines = build_lines(*first);
    const std::vector<std::string> expected = {
        "Plain twelve point line.",         //
        "Scaled heading eighteen",          // font size 1, scaled 18x by the text matrix
        "Kerned words here",                // word gaps made by kerning only
        "Area is 5 m\u00B2 in total.",     // superscript 2 stays raised
        "Slanted synthetic italic line.",   // sheared text matrix
        "1111 and 11.11 stay together."};
    REQUIRE(texts(lines) == expected);
    CHECK(lines[0].size == 12.0f && !lines[0].bold);
    CHECK(lines[1].size == 18.0f && lines[1].bold);
    CHECK(lines[0].baseline < lines[1].baseline);   // y grows downwards
    CHECK(lines[0].font != 0 && lines[0].font != lines[1].font);

    // Page 2 has /Rotate 90: its text must come out upright, top to bottom.
    const auto second = doc->read_page(1);
    REQUIRE(second.has_value());
    CHECK_EQ(second->skipped_rotated, std::size_t{0});
    const std::vector<Line> rotated = build_lines(*second);
    const std::vector<std::string> expected_rotated = {"Rotated page heading", "First line on the rotated page.",
                                                       "Second line on the rotated page."};
    REQUIRE(texts(rotated) == expected_rotated);
    CHECK(rotated[0].baseline < rotated[1].baseline && rotated[1].baseline < rotated[2].baseline);
    CHECK(rotated[0].x1 - rotated[0].x0 > 5 * (rotated[0].y1 - rotated[0].y0));   // wide, not tall

    CHECK(!doc->read_page(7).has_value());   // no such page: an error, not a crash

    // Page 4 holds a listing in Courier. Fonts are measured while reading.
    const auto fourth = doc->read_page(3);
    REQUIRE(fourth.has_value());
    const std::vector<Line> listing = build_lines(*fourth);
    REQUIRE(listing.size() >= 3);
    const std::vector<FontFacts> fonts = doc->fonts();
    REQUIRE(listing[0].font < fonts.size() && listing[1].font < fonts.size());
    CHECK(!fonts[listing[0].font].monospace);                 // "The listing below ..." in Helvetica
    CHECK(fonts[listing[1].font].monospace);                  // "int main(void) {" in Courier
    CHECK(std::fabs(fonts[listing[1].font].advance - 0.6f) < 0.01f);
}

TEST(monospace_is_measured_not_taken_from_the_font_name) {
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "fonts.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(0);
    REQUIRE(page.has_value());
    const std::vector<Line> lines = build_lines(*page);
    REQUIRE(lines.size() == 9);
    const std::vector<FontFacts> fonts = doc->fonts();
    REQUIRE(lines[1].font != 0 && lines[1].font < fonts.size());
    REQUIRE(lines[6].font != 0 && lines[6].font < fonts.size());
    // "ListingSans": no fixed-pitch flag and nothing in the name, but every character is 0.5 em wide.
    CHECK(fonts[lines[1].font].monospace);
    CHECK(std::fabs(fonts[lines[1].font].advance - 0.5f) < 0.005f);
    // "MonotypeCorsiva": fixed-pitch flag set and "mono" in the name, but the widths differ.
    CHECK(!fonts[lines[6].font].monospace);
    CHECK(!fonts[lines[0].font].monospace);   // Helvetica

    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "fonts.pdf";
    options.output_dir = fresh_temp_dir("e2e_fonts");
    options.headings = HeadingMode::None;
    REQUIRE(convert(options).has_value());
    const std::string text = all_section_text(options.output_dir);
    // The listing keeps its columns: the indentation and the aligned operands and comment.
    CHECK(text.contains("```\n"
                        "start:\n"
                        "    mov   r0, #0        ; counter\n"
                        "loop:\n"
                        "    add   r0, r0, #1\n"
                        "    b     loop\n"
                        "```\n"));
    CHECK(text.contains("\n\nThis note is set in a font that claims to be fixed pitch, but its letters have "
                        "different widths, so it is ordinary text and its lines are joined into one paragraph.\n"));
}

TEST(end_to_end_with_bookmarks) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "sample.pdf";
    options.output_dir = fresh_temp_dir("e2e_bookmarks");
    const auto report = convert(options);
    if (!report) std::fprintf(stderr, "    %s\n", report.error().message.c_str());
    REQUIRE(report.has_value());
    CHECK_EQ(report->pages, 5);
    CHECK(report->heading_source == HeadingSource::Bookmark);
    CHECK_EQ(report->bookmarks_total, std::size_t{13});
    CHECK_EQ(report->bookmarks_located, std::size_t{13});
    CHECK_EQ(report->sections, std::size_t{14});          // front matter + 13 headings
    CHECK_EQ(report->furniture.removed_lines, std::size_t{8});

    const fs::path dir = options.output_dir;
    const std::string thermal = read_file(dir / "sections/0011-3-1-thermal-derating.md");
    // The condition AND its exception must survive, with the page it came from.
    CHECK(thermal.contains("<!-- page 3 -->\n\nIf the temperature exceeds 85 \xC2\xB0" "C, the controller shall "
                           "reduce the charging current unless emergency mode is enabled.\n"));
    CHECK(thermal.contains("  number: \"3.1\"\n  level: 2\n  heading_from: bookmark\n  page_start: 3\n  page_end: 4\n"));
    CHECK(thermal.contains("  parent: \"sections/0010-3-charging-sequence\"\n"));
    CHECK(thermal.contains("> [3 Charging sequence](0010-3-charging-sequence.md) > **3.1 Thermal derating**"));

    const std::string limits = read_file(dir / "sections/0008-2-1-1-limits.md");
    CHECK(limits.contains("```text\nParameter | Min | Typ | Max | Unit\nLogic supply voltage | 3.0 | 3.3 | 3.6 | V\n"));
    // The row without a typical value keeps its maximum under "Max".
    CHECK(limits.contains("\nOutput current | 0 |  | 200 | A\n```\n"));

    const std::string terms = read_file(dir / "sections/0005-1-2-terms.md");
    CHECK(terms.contains("The term inter-rupt latency means"));

    const std::string everything = all_section_text(dir);
    CHECK(!everything.contains("ACME Confidential"));          // footer gone from every section
    CHECK(!everything.contains("\n3.1 Thermal derating\n"));   // heading line is not repeated as body
    CHECK(read_file(dir / "document.md").contains("* Removed 8 running header/footer lines (2 patterns):"));
}

TEST(end_to_end_single_file) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "sample.pdf";
    options.single_file = true;
    const fs::path dir = fresh_temp_dir("e2e_single");
    options.output_dir = dir / "sample.htpd";
    const auto report = convert(options);
    if (!report) std::fprintf(stderr, "    %s\n", report.error().message.c_str());
    REQUIRE(report.has_value());
    CHECK_EQ(report->sections, std::size_t{14});
    REQUIRE(fs::is_regular_file(options.output_dir));
    const std::string f = read_file(options.output_dir);
    CHECK(f.starts_with("---\nhtpd_file: \"0.1\"\ntitle: \"ACME DC Charger Controller Reference Manual\"\n"));
    // The rules for the AI model come first, then the whole contents.
    CHECK(f.contains("# How to read this file\n"));
    CHECK(f.contains("say: \"Not found in this file.\" Never guess."));
    CHECK(f.contains("  * [S11] 3.1 Thermal derating - pages 3-4\n"));
    // Every section: fields for programs, a heading, its place, its text with pages.
    CHECK(f.contains("<!-- htpd section {\"n\":11,\"id\":\"sections/0011-3-1-thermal-derating\",\"number\":\"3.1\","
                     "\"level\":2,\"pages\":[3,4,4],\"parent\":\"sections/0010-3-charging-sequence\"} -->\n"
                     "## [S11] 3.1 Thermal derating\n\nPath: 3 Charging sequence > 3.1 Thermal derating - pages 3-4\n\n"
                     "<!-- page 3 -->\n\nIf the temperature exceeds 85 \xC2\xB0" "C"));
    CHECK(f.contains("\nOutput current | 0 |  | 200 | A\n```\n"));
    CHECK(f.ends_with("[^source-pdf]: sample.pdf\n"));

    // A second run needs --force; a file that is not HTPD is never replaced.
    CHECK(!convert(options).has_value());
    options.force = true;
    CHECK(convert(options).has_value());
    const fs::path other = dir / "notes.txt";
    { std::ofstream(other) << "my notes"; }
    options.output_dir = other;
    CHECK(!convert(options).has_value());
    CHECK_EQ(read_file(other), std::string("my notes"));
    options.output_dir = dir;   // a folder
    CHECK(!convert(options).has_value());
}

TEST(end_to_end_markdown) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "sample.pdf";
    options.markdown = true;
    const fs::path dir = fresh_temp_dir("e2e_markdown");
    options.output_dir = dir / "sample.md";
    const auto report = convert(options);
    if (!report) std::fprintf(stderr, "    %s\n", report.error().message.c_str());
    REQUIRE(report.has_value());
    CHECK_EQ(report->files, std::size_t{1});
    const std::string f = read_file(options.output_dir);
    CHECK(f.starts_with("# ACME DC Charger Controller Reference Manual\n\nText of \"sample.pdf\" (5 pages), made by HTPD. [p N] marks "));
    CHECK(f.contains("say so.\n\n[p 1] ACME DC Charger Controller\n\nReference Manual\n\nDocument ACME-RM-042, Rev 1.2\n\n[p 2]\n# Revision history\n"));
    CHECK(f.contains("\n\n### 2.1.1 Limits\nParameter | Min | Typ | Max | Unit\n-|-|-|-|-\nLogic supply voltage | 3.0 | 3.3 | 3.6 | V\n"));
    CHECK(f.contains("\nOutput current | 0 | | 200 | A\n\n## 2.2 Contactor\n"));
    CHECK(f.contains("\n\n## 1.2 Terms\n- EVSE: electric vehicle supply equipment.\n- CCS: combined charging system.\n\nThe term inter-rupt "));
    CHECK(f.contains("\n\n[p 5]\n# Appendix A Register map\n\n## A.1 Status register\nBit | Name | Access | Reset | Description\n"));
    CHECK(f.ends_with("\n\n[Not in this text: the header and footer of the pages (\"ACME DC Charger Controller Reference Manual Rev 1.2\", "
                      "\"ACME Confidential Page 2\").]\n"));
    for (const char* own : {"[S1]", "<!--", "Path:", "# Contents", "Front matter", "sha256"}) CHECK(!f.contains(own));

    // The name when none is given: that of the PDF. The form is one of three.
    CHECK(!convert(options).has_value());   // it is there: --force
    options.force = true;
    CHECK(convert(options).has_value());
    options.single_file = true;
    CHECK(!convert(options).has_value());
}

TEST(end_to_end_markdown_figures_and_a_table_over_pages) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "figures.pdf";
    options.output_dir = fresh_temp_dir("e2e_markdown_figures") / "charger.md";
    options.markdown = true;
    options.ocr = OcrMode::Off;
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->files, std::size_t{3});
    std::string f = read_file(options.output_dir);
    CHECK(f.contains("from the grid to the battery.\n\n![F1](charger_figures/F1.png)\n"));
    CHECK(f.contains("\nFigure 1. Power path of the charger\n"));
    CHECK(f.contains("![F3](charger_figures/F2.png)"));
    CHECK(read_file(options.output_dir.parent_path() / "charger_figures" / "F1.png").starts_with("\x89PNG"));
    options.figures = false;
    options.force = true;
    REQUIRE(convert(options).has_value());
    f = read_file(options.output_dir);
    CHECK(!f.contains("![F") && f.contains("\nFigure 1. Power path of the charger\n"));
    CHECK(!fs::exists(options.output_dir.parent_path() / "charger_figures"));

    // The parts of a table over a page break are one table here, unless it is asked for otherwise.
    options.input = fs::path(HTPD_TEST_DATA) / "multipage_table.pdf";
    options.output_dir = fresh_temp_dir("e2e_markdown_pages") / "parts.md";
    REQUIRE(convert(options).has_value());
    f = read_file(options.output_dir);
    CHECK(f.contains("Part | Name | Qty | Price\n-|-|-|-\n"));
    CHECK(f.contains("\n[p 2] P00") && f.contains("\n[p 4] P01"));
    CHECK_EQ(f.find("Part | Name", f.find("Part | Name") + 1), f.find("Part | Name | Qty | Price\n-|-|-|-\nX1 | Gasket"));   // the head once, then the spare parts
    options.table_pages = TablePages::Split;
    REQUIRE(convert(options).has_value());
    CHECK(read_file(options.output_dir).contains("\n\n[p 2] Part | Name | Qty | Price\n-|-|-|-\nP00"));
}

TEST(reader_reads_links_to_other_places_of_the_document) {
    auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "links.pdf");
    REQUIRE(doc.has_value());
    const auto first = doc->read_page(0);
    REQUIRE(first.has_value());
    // The jump to 2.1; the web link is not a place in the document.
    REQUIRE(first->links.size() == 1);
    CHECK_EQ(first->links[0].text, std::string("dmcontrol"));
    CHECK_EQ(first->links[0].target_page, 1);
    CHECK(first->links[0].has_target_point);
    CHECK_EQ(first->links[0].target_y, 416.0f);   // 16 points above the heading at 400
    const auto third = doc->read_page(2);
    REQUIRE(third.has_value() && third->links.size() == 1);
    CHECK_EQ(third->links[0].text, std::string("Registers"));
    CHECK(!third->links[0].has_target_point);     // the page as a whole
}

TEST(links_lead_from_section_to_section) {
    // Page 0: section A with a link; page 1: section B at the top, C in the middle.
    std::vector<Line> lines;
    lines.push_back(make_line(0, "A heading", 100));
    lines.push_back(make_line(0, "See the control register here.", 120));
    lines.push_back(make_line(1, "B heading", 100));
    lines.push_back(make_line(1, "Text of B.", 120));
    lines.push_back(make_line(1, "C heading", 400));
    lines.push_back(make_line(1, "Text of C, see A.", 420));
    std::vector<Section> sections(3);
    for (std::size_t i = 0; i < 3; ++i) sections[i].order = i;
    sections[0].first_line = 0;
    sections[1].first_line = 2;
    sections[2].first_line = 4;
    std::vector<std::vector<PageLink>> links(2);
    const Affine flip{1, 0, 0, -1, 0, 792};   // user space -> display space of a letter page
    // "control register" on line 1 jumps to a point just above the heading of C (user y = 792 - 390).
    links[0].push_back({140, 110, 230, 122, "control  register", 1, true, 72, 402});
    links[0].push_back({140, 110, 230, 122, "control register", 1, true, 72, 402});   // the same again
    // "A" in C jumps to page 0 as a whole; a link inside B to B itself is left out.
    links[1].push_back({160, 410, 170, 422, "A", 0, false, 0, 0});
    links[1].push_back({72, 110, 120, 122, "B", 1, true, 72, 700});
    // A page number of a list of contents, and a box without words: nothing to read, left out.
    links[0].push_back({140, 110, 230, 122, "45", 1, true, 72, 402});
    links[0].push_back({140, 110, 230, 122, "", 1, false, 0, 0});
    attach_links(sections, lines, links, std::vector<Affine>{flip, flip});
    REQUIRE(sections[0].links.size() == 1);
    CHECK_EQ(sections[0].links[0].text, std::string("control register"));
    CHECK_EQ(sections[0].links[0].target, std::size_t{2});
    CHECK_EQ(sections[0].links[0].page, 1);
    CHECK(sections[1].links.empty());
    REQUIRE(sections[2].links.size() == 1);
    CHECK_EQ(sections[2].links[0].target, std::size_t{0});
}

TEST(end_to_end_signs_read_from_their_shape_are_listed_in_the_notes) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "wrong_signs.pdf";
    options.output_dir = fresh_temp_dir("wrong_signs");
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->signs, std::size_t{7});   // from page 2 on "Symbol" is the name of a font of text
    CHECK_EQ(report->unread, std::size_t{3});
    const std::string document = read_file(options.output_dir / "document.md");
    CHECK(document.contains("5.0 \u00B1 0.3 \u03BCm at 20 \u00B0C"));
    CHECK(document.contains("* 7 signs were read from their shape, because the PDF gives them the code of another "
                            "character or none: `2` as `\u2212` (1), `6` as `\u00B1` (1), `m` as `\u03BC` (1), "
                            "without a code `=` (1), `\u00B0` (1), `\u2264` (1), `\u2265` (1).\n"));
    CHECK(document.contains("* 3 characters have no code in the PDF and could not be read: they are missing in the text.\n"));
}

TEST(end_to_end_hidden_text_is_left_out_and_counted) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "hidden_text.pdf";
    options.output_dir = fresh_temp_dir("hidden_text");
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->skipped_hidden, std::size_t{100 + 23});
    CHECK(read_file(options.output_dir / "document.md").contains("* Skipped 123 characters of hidden text ("));
    const std::string text = all_section_text(options.output_dir);
    CHECK(text.contains("The limit is 32 A.") && !text.contains("40 A"));
    const auto inspected = inspect(options.input);
    REQUIRE(inspected.has_value());
    CHECK_EQ(inspected->skipped_hidden, std::size_t{100 + 23});
}

TEST(end_to_end_awkward_font_names_give_valid_text) {
    // font_names.pdf: one font name is Shift-JIS, the other is cut in the notes in the middle of a character.
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "font_names.pdf";
    options.output_dir = fresh_temp_dir("font_names");
    REQUIRE(convert(options).has_value());
    const std::string notes = read_file(options.output_dir / "document.md");
    CHECK(notes.contains("body: \u660E\u671D\u660E\u671D"));   // a name that is valid text stays as it is
    CHECK(notes.contains("heading 1: "));
    std::istringstream in(notes);
    for (std::string line; std::getline(in, line);) CHECK_EQ(line, text::sanitize_utf8(line));
    CHECK(!notes.contains("\u671D\uFFFD"));                     // cut between two characters
    CHECK(notes.contains("* Made by: Microsoft Word" + std::string(45, '.') + ", read as "));
}

TEST(end_to_end_figures_are_stored_with_their_caption) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "figures.pdf";
    options.output_dir = fresh_temp_dir("e2e_figures");
    options.ocr = OcrMode::Off;
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->figures, std::size_t{3});   // the diagram and the photo twice; not the table, listing or logo
    const std::string text = all_section_text(options.output_dir);
    CHECK(text.contains("shows how power flows from the grid to the battery.\n\n<!-- figure F1 -->\n"
                        "![F1: Figure 1. Power path of the charger](../figures/F0001.png)\n"));
    CHECK(text.contains("A photo of the charger follows.\n\n<!-- figure F2 -->\n![F2: picture on page 1]"));
    CHECK(text.contains("Voltage | 200 | 480"));   // the table stays text
    const std::string png = read_file(options.output_dir / "figures" / "F0001.png");
    CHECK(png.starts_with("\x89PNG"));
    CHECK(fs::exists(options.output_dir / "figures" / "F0002.png"));
    // The same photo on page 2 is stored once: its image line points at the picture of F2.
    CHECK(text.contains("<!-- figure F3 -->\n![F3: picture on page 2](../figures/F0002.png)\n"));
    CHECK(!fs::exists(options.output_dir / "figures" / "F0003.png"));

    // The single file: the image line points at the picture at its end.
    options.output_dir = fresh_temp_dir("e2e_figures_single") / "f.htpd";
    options.single_file = true;
    REQUIRE(convert(options).has_value());
    const std::string single = read_file(options.output_dir);
    CHECK(single.contains("![F1: Figure 1. Power path of the charger](#F1)\n"));
    CHECK(single.contains("\n12. A line `![F<n>: caption](#F<n>)` stands where a figure"));
    const std::size_t at = single.find("\n# Figures\n");
    REQUIRE(at != std::string::npos);
    CHECK(at > single.find("[^source-pdf]: figures.pdf"));   // after all the text
    CHECK(single.find("<!-- htpd figure {\"id\":\"F1\",\"page\":1,\"kind\":\"drawing\","
                      "\"caption\":\"Figure 1. Power path of the charger\"", at) != std::string::npos);
    CHECK(single.find("```base64\niVBORw0KGgo", at) != std::string::npos);   // base64 of a PNG
    CHECK(single.contains("![F3: picture on page 2](#F2)\n"));
    CHECK(single.find("\"id\":\"F3\"", at) == std::string::npos);   // no second copy of the picture

    // Switched off: no figures, and the text is the same as before figures existed.
    options.single_file = false;
    options.figures = false;
    options.output_dir = fresh_temp_dir("e2e_figures_off");
    REQUIRE(convert(options).has_value());
    CHECK(!all_section_text(options.output_dir).contains("<!-- figure"));
    CHECK(!fs::exists(options.output_dir / "figures"));
}

TEST(end_to_end_a_ruled_table_is_read_from_its_lines) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "ruled_tables.pdf";
    options.output_dir = fresh_temp_dir("e2e_ruled");
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->lattice.tables, std::size_t{2});        // the merged table and the one of two columns, not the chart
    CHECK_EQ(report->lattice.spans, std::size_t{5});
    const std::string text = all_section_text(options.output_dir);
    CHECK(text.contains("Region [=] | Area [=] | Sales [>>] |  | \n |  | Q1 | Q2 | Q3\n"));
    CHECK(text.contains("North [=] | Urban | 10 | 11 | 12\n | Rural | 5 | 6 | 7\n"));
    CHECK(text.contains("Operating voltage | The controller works from 3.0 V to 3.6 V and switches itself off below 2.7 V.\n"
                        "Protection class | IP20"));
    CHECK(!text.contains("40 | "));                              // the numbers of the chart are not a table
    CHECK(read_file(options.output_dir / "document.md").contains("2 tables read from the lines drawn on the pages (8 rows)"));

    // Without the lines the table is read by its text alone: no spans.
    options.output_dir = fresh_temp_dir("e2e_ruled_text");
    options.tables = TableMode::Text;
    const auto plain = convert(options);
    REQUIRE(plain.has_value());
    CHECK_EQ(plain->lattice.tables, std::size_t{0});
    CHECK(!all_section_text(options.output_dir).contains("[=]"));
}

TEST(end_to_end_words_broken_at_line_ends_are_written_whole_when_the_document_has_them) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "broken_words.pdf";
    options.output_dir = fresh_temp_dir("e2e_broken_words");
    REQUIRE(convert(options).has_value());
    const std::string text = all_section_text(options.output_dir);
    CHECK(text.contains("answers every interrupt of the timer. The interrupt with the lowest number comes first"));
    CHECK(text.contains("and the soft-ware clears its flag."));      // "software" stands nowhere whole
    CHECK(text.contains("IRQ | Flag of the interrupt line\n"));      // a table drawn with lines
    CHECK(text.contains("IE | Enables the interrupt again | 0\n"));  // a table stored cell by cell
}

TEST(end_to_end_a_table_over_a_page_break_is_one_block_with_a_page_mark_when_asked) {
    const auto count = [](const std::string& text, const std::string& what) {
        std::size_t n = 0;
        for (std::size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + what.size())) ++n;
        return n;
    };
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "multipage_table.pdf";
    options.output_dir = fresh_temp_dir("e2e_pages_split");
    REQUIRE(convert(options).has_value());
    const std::string split = all_section_text(options.output_dir);
    // One block per page, each under the mark of its page.
    CHECK_EQ(count(split, "```text\nPart | Name | Qty | Price\n"), std::size_t{5});
    CHECK(split.contains("```\n\n<!-- page 2 -->\n\n```text\nPart | Name | Qty | Price\n"));

    options.output_dir = fresh_temp_dir("e2e_pages_join");
    options.table_pages = TablePages::Join;
    REQUIRE(convert(options).has_value());
    const std::string joined = all_section_text(options.output_dir);
    // The table of the parts list is one block, with the page mark between two rows; the header printed
    // again is kept. The table under "Spare parts" is another one: a heading and a paragraph stand before it.
    CHECK_EQ(count(joined, "```text\nPart | Name | Qty | Price\n"), std::size_t{2});
    CHECK(joined.contains("\n<!-- page 2 -->\nPart | Name | Qty | Price\nP00"));
    CHECK(joined.contains("\n<!-- page 4 -->\nPart | Name | Qty | Price\nP01"));
    CHECK(joined.contains("```text\nPart | Name | Qty | Price\nX1 | Gasket | 4 | 1.10"));
    CHECK(read_file(options.output_dir / "document.md").contains("1 table that goes on over a page break is written as one block"));

    // The rows are the same, in the same order, with or without the marks.
    const auto rows_of = [](const std::string& text) {
        std::string out;
        std::istringstream in(text);
        for (std::string line; std::getline(in, line);) {
            if (line.contains(" | ") && !line.starts_with("*") && !line.starts_with("#")) out += line + "\n";
        }
        return out;
    };
    CHECK_EQ(rows_of(joined), rows_of(split));
}

TEST(end_to_end_ocr_reads_pictures_and_scanned_pages) {
    OcrOptions probe;
    if (!find_ocr(probe).available) {
        std::printf("     (skipped: the tesseract program is not installed)\n");
        return;
    }
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "ocr.pdf";
    options.output_dir = fresh_temp_dir("e2e_ocr");
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->ocr.pages_read, std::size_t{1});
    CHECK_EQ(report->ocr.pictures_read, std::size_t{2});
    CHECK_EQ(report->ocr.reused, std::size_t{1});   // page 3 shows the picture of page 1: read once, used twice
    const std::string text = all_section_text(options.output_dir);
    // the picture's lines stand between the text above and below it
    // the picture is stored as a figure, and its words follow it, before the text below it
    CHECK(text.contains("The picture below shows the connector.\n\n<!-- figure F1 -->\n"
                        "![F1: picture on page 1](../figures/F0001.png)\n\nConnector J7 pin 3 is CAN high.\n\n"
                        "Pin 4 is CAN low.\n\nMore text follows the picture."));
    CHECK(text.contains("The fuse is rated 16 A."));
    CHECK(text.contains("ocr_pages: [2]"));
    CHECK(text.contains("The connector picture again.\n\n<!-- figure F3 -->\n![F3: picture on page 3](../figures/F0001.png)"
                        "\n\nConnector J7 pin 3 is CAN high.\n\nPin 4 is CAN low."));
    CHECK(read_file(options.output_dir / "document.md").contains("Text in pictures was read by OCR"));

    options.output_dir = fresh_temp_dir("e2e_ocr_single");
    options.output_dir /= "ocr.htpd";
    options.single_file = true;
    REQUIRE(convert(options).has_value());
    const std::string single = read_file(options.output_dir);
    CHECK(single.contains(",\"ocr\":[2]} -->"));
    CHECK(single.contains("\n11. Some text was read from pictures by OCR"));

    // Without OCR the scanned page is missing, and the file says so.
    options.single_file = false;
    options.output_dir = fresh_temp_dir("e2e_ocr_off");
    options.ocr = OcrMode::Off;
    const auto off = convert(options);
    REQUIRE(off.has_value());
    CHECK_EQ(off->ocr.pages_unread, std::size_t{1});
    CHECK(!all_section_text(options.output_dir).contains("fuse"));
    const std::string notes = read_file(options.output_dir / "document.md");
    CHECK(notes.contains("could not be read as text: no OCR program"));
    // ... but the page is kept as a picture, so nothing of it is lost
    CHECK_EQ(off->ocr.page_pictures, std::size_t{1});
    CHECK(notes.contains("kept as a picture of the whole page"));
    CHECK(all_section_text(options.output_dir).contains("Page 2: picture of the whole page (it has no text layer)"));
}

TEST(end_to_end_actual_text_says_what_glyphs_mean) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "actualtext.pdf";
    options.output_dir = fresh_temp_dir("e2e_actualtext") / "actualtext.htpd";
    options.single_file = true;
    REQUIRE(convert(options).has_value());
    const std::string text = read_file(options.output_dir);
    CHECK(text.contains("Before Hello after."));                       // not "XYZ"
    CHECK(text.contains("ચાર્જર"));      // ચાર્જર, from UTF-16
    CHECK(!text.contains("XYZ"));
    CHECK(!text.contains("abcd"));
}

TEST(end_to_end_links) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "links.pdf";
    options.output_dir = fresh_temp_dir("e2e_links");
    REQUIRE(convert(options).has_value());
    const std::string overview = read_file(options.output_dir / "sections/0001-1-overview.md");
    CHECK(overview.contains("# Links\n\n* `dmcontrol` \u2192 [2.1 dmcontrol](0003-2-1-dmcontrol.md) - page 2\n"));
    CHECK(read_file(options.output_dir / "sections/0004-3-appendix.md")
              .contains("* `Registers` \u2192 [2 Registers](0002-2-registers.md) - page 2\n"));
    CHECK(read_file(options.output_dir / "document.md").contains("* 3 links of the PDF from one section to another"));

    options.single_file = true;
    options.output_dir = fresh_temp_dir("e2e_links_single") / "links.htpd";
    REQUIRE(convert(options).has_value());
    const std::string f = read_file(options.output_dir);
    CHECK(f.contains("<!-- htpd links -->\n* `dmcontrol` \u2192 [S3] 2.1 dmcontrol - page 2\n"));
    CHECK(f.contains("<!-- htpd links -->\n* `Overview` \u2192 [S1] 1 Overview - page 1\n"));
}

TEST(end_to_end_without_bookmarks) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "sample_nobookmarks.pdf";
    options.output_dir = fresh_temp_dir("e2e_text");
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK(report->heading_source == HeadingSource::Numbering);
    CHECK_EQ(report->sections, std::size_t{14});
    CHECK(fs::exists(options.output_dir / "sections/0011-3-1-thermal-derating.md"));
    CHECK(fs::exists(options.output_dir / "sections/0014-a-1-status-register.md"));
}

TEST(end_to_end_rotation_scaling_and_spacing) {
    const auto report = inspect(fs::path(HTPD_TEST_DATA) / "lowlevel.pdf");
    REQUIRE(report.has_value());
    CHECK_EQ(report->meta.page_count, 4);
    CHECK_EQ(report->skipped_rotated, std::size_t{22});   // "VERTICAL SIDE LABEL" + "DRAFT"
    const std::vector<std::string> found = titles(report->headings);
    // Font size 1 scaled 18x by the text matrix is seen as 18 pt; text on a /Rotate 90 page reads upright.
    CHECK(std::ranges::find(found, "Scaled heading eighteen") != found.end());
    CHECK(std::ranges::find(found, "Rotated page heading") != found.end());
    // Without numbers the level follows the font size: 18 pt, 14 pt, 12 pt.
    CHECK(report->heading_source == HeadingSource::FontSize);
    for (const Heading& h : report->headings) {
        if (h.title == "Scaled heading eighteen") CHECK_EQ(h.level, 1);
        if (h.title == "Rotated page heading") CHECK_EQ(h.level, 2);
        if (h.title == "Kerned words here") CHECK_EQ(h.level, 3);
    }

    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "lowlevel.pdf";
    options.output_dir = fresh_temp_dir("e2e_lowlevel");
    options.headings = HeadingMode::None;
    REQUIRE(convert(options).has_value());
    const std::string text = all_section_text(options.output_dir);
    CHECK(text.contains("Kerned words here"));                 // spaces made only by kerning
    CHECK(text.contains("Area is 5 m\u00B2 in total."));      // superscript stays raised, in its line
    CHECK(text.contains("1111 and 11.11 stay together."));
    CHECK(text.contains("Slanted synthetic italic line."));
    CHECK(text.contains("Left column line 6 continues here Right column line 1 continues here"));
    CHECK(!text.contains("DRAFT"));
    // A listing keeps its lines, its indentation, its inner spacing and its empty line.
    CHECK(text.contains("The listing below shows the main loop.\n\n"
                        "```\n"
                        "int main(void) {\n"
                        "    int state = 0;\n"
                        "    if (state == 0) {\n"
                        "        start();   // begin\n"
                        "    }\n"
                        "\n"
                        "    return state;\n"
                        "}\n"
                        "```\n"));
    // One monospace line inside a sentence is a term, not a listing.
    CHECK(text.contains("\n\nSet the file name in charger.conf before the first start.\n"));
}

// ---- tagged PDF (tests/data/tagged.pdf, tagged_disagree.pdf) -----------------

namespace {

ConvertOptions tagged_options(const char* pdf, const char* name, bool use_tags = true) {   // On or Off, whatever the PDF has
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / pdf;
    options.output_dir = fresh_temp_dir(name);
    options.ocr = OcrMode::Off;
    options.tags = use_tags ? TagMode::On : TagMode::Off;
    return options;
}

// The text of the section with this file name, from the heading's "# Text" on.
std::string section_text(const fs::path& dir, const char* file) {
    const std::string all = read_file(dir / "sections" / file);
    const auto at = all.find("# Text\n");
    return at == std::string::npos ? all : all.substr(at);
}

}  // namespace

TEST(tags_reader_gives_the_structure_tree_and_the_marks_of_the_text) {
    const auto doc = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "tagged.pdf");
    REQUIRE(doc.has_value());
    const auto page = doc->read_page(0);
    REQUIRE(page.has_value());
    REQUIRE(page->tags.present());
    const auto count = [&](std::string_view type) {
        return std::ranges::count_if(page->tags.nodes, [&](const TagNode& n) { return n.type == type; });
    };
    CHECK_EQ(count("H1"), 1);
    CHECK_EQ(count("H2"), 1);
    CHECK_EQ(count("Table"), 1);
    CHECK_EQ(count("TR"), 6);
    CHECK_EQ(count("TH"), 4);
    CHECK_EQ(count("LI"), 3);
    CHECK_EQ(count("Figure"), 1);
    CHECK_EQ(count("Caption"), 1);
    // Spans of table cells.
    CHECK(std::ranges::any_of(page->tags.nodes, [](const TagNode& n) { return n.type == "TD" && n.col_span == 2; }));
    CHECK(std::ranges::any_of(page->tags.nodes, [](const TagNode& n) { return n.type == "TD" && n.row_span == 2; }));
    // The drawing carries a marked-content ID; header and footer are artifacts without one.
    CHECK_EQ(page->tags.objects.size(), std::size_t{1});
    std::size_t artifacts = 0, marked = 0;
    for (const Glyph& g : page->glyphs) {
        if (g.is_space) continue;
        if (g.artifact) {
            ++artifacts;
            CHECK(g.mcid < 0);
        } else if (g.mcid >= 0) {
            ++marked;
        }
    }
    CHECK_EQ(artifacts, std::size_t{25});   // the letters of "Charger overview sheet" and "Page 1"
    CHECK(marked > 200);

    // Without tags asked for, or in a PDF without tags, the page is read as before.
    const auto plain = doc->read_page(0, false);
    REQUIRE(plain.has_value());
    CHECK(!plain->tags.present());
    CHECK(std::ranges::all_of(plain->glyphs, [](const Glyph& g) { return g.mcid < 0 && !g.artifact; }));
    const auto sample = PdfDocument::open(fs::path(HTPD_TEST_DATA) / "sample.pdf");
    REQUIRE(sample.has_value());
    const auto untagged = sample->read_page(0);
    REQUIRE(untagged.has_value());
    CHECK(!untagged->tags.present());
    CHECK(std::ranges::all_of(untagged->glyphs, [](const Glyph& g) { return g.mcid < 0 && !g.artifact; }));
}

TEST(tags_headings_come_from_h1_and_h2_with_their_levels) {
    ConvertOptions options = tagged_options("tagged.pdf", "tags_headings");
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK(report->heading_source == HeadingSource::Tags);
    CHECK_EQ(report->sections, std::size_t{3});
    CHECK_EQ(report->headings_from_tags, std::size_t{3});
    CHECK(fs::exists(options.output_dir / "sections/0001-introduction.md"));
    const std::string scope = read_file(options.output_dir / "sections/0002-scope.md");
    CHECK(scope.contains("heading_from: tags"));
    CHECK(scope.contains("level: 2"));
    CHECK(scope.contains("parent: \"sections/0001-introduction\""));
    CHECK(read_file(options.output_dir / "sections/0003-details.md").contains("level: 2"));
    // The notes say where the structure comes from.
    const std::string notes = read_file(options.output_dir / "document.md");
    CHECK(notes.contains("Structure from PDF tags: 3 headings, 1 tables (6 rows), 1 lists (3 items), 1 figures, "
                         "4 artifact lines"));
    CHECK(notes.contains("headings_from: tags"));

    // The headings are set in the body font: nothing but the tags finds them.
    const auto plain = convert(tagged_options("tagged.pdf", "tags_headings_off", false));
    REQUIRE(plain.has_value());
    CHECK(plain->heading_source == HeadingSource::None);
    CHECK(!plain->tags.any());
}

TEST(tags_give_table_cells_over_several_lines) {
    ConvertOptions options = tagged_options("tagged.pdf", "tags_table_lines");
    REQUIRE(convert(options).has_value());
    const std::string text = section_text(options.output_dir, "0002-scope.md");
    CHECK(text.contains("Name | Description | Min | Max\n"
                        "VIN | Supply voltage of the main power stage at the connector | -0.5 | 32\n"));
    // The rows stand under the page and in a block of rows.
    CHECK(text.contains("```text\nName | Description | Min | Max\n"));
}

TEST(tags_place_a_row_whose_empty_cell_the_tags_leave_out) {
    ConvertOptions options = tagged_options("tagged.pdf", "tags_table_short");
    REQUIRE(convert(options).has_value());
    // The tags name four cells for the IOUT row's Min/Max columns only three: 2.5 stands under Max.
    CHECK(section_text(options.output_dir, "0002-scope.md").contains("\nIOUT | Output current |  | 2.5\n"));
}

TEST(tags_write_row_and_column_spans_in_the_cell_they_start_in) {
    ConvertOptions options = tagged_options("tagged.pdf", "tags_table_spans");
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->tags.spans, std::size_t{2});
    const std::string text = section_text(options.output_dir, "0002-scope.md");
    CHECK(text.contains("\nCombined limits [>] |  | -1 | 40\n"));       // over two columns: the next cell is covered
    CHECK(text.contains("\nGroup [=] | Alpha | 1 | 2\n | Beta | 3 | 4\n"));   // over two rows: the cell below is covered
}

TEST(tags_make_every_list_item_a_paragraph) {
    ConvertOptions options = tagged_options("tagged.pdf", "tags_list");
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->tags.lists, std::size_t{1});
    CHECK_EQ(report->tags.list_items, std::size_t{3});
    const std::string text = section_text(options.output_dir, "0002-scope.md");
    CHECK(text.contains("\nA. Connect the vehicle\n\nB. Check the lock and the cable temperature\n\nC. Start charging\n"));
    // Without the tags the labels are no list marks: the items run together.
    ConvertOptions off = tagged_options("tagged.pdf", "tags_list_off", false);
    REQUIRE(convert(off).has_value());
    CHECK(all_section_text(off.output_dir).contains("A. Connect the vehicle B. Check the lock and the cable temperature C. Start charging"));
}

TEST(tags_give_a_figure_with_its_caption) {
    ConvertOptions options = tagged_options("tagged.pdf", "tags_figure");
    options.figures = true;
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->figures, std::size_t{1});
    CHECK_EQ(report->tags.figures, std::size_t{1});
    CHECK(all_section_text(options.output_dir).contains("![F1: Power path of the charger](../figures/F0001.png)"));
    // A drawing of one rectangle and a caption without "Figure N" is no figure for the ordinary rules.
    ConvertOptions off = tagged_options("tagged.pdf", "tags_figure_off", false);
    off.figures = true;
    const auto plain = convert(off);
    REQUIRE(plain.has_value());
    CHECK_EQ(plain->figures, std::size_t{0});
}

TEST(tags_take_header_and_footer_artifacts_out_and_list_them) {
    ConvertOptions options = tagged_options("tagged.pdf", "tags_artifacts");
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->tags.artifact_lines, std::size_t{4});
    CHECK_EQ(report->furniture.removed_lines, std::size_t{4});
    const std::string text = all_section_text(options.output_dir);
    CHECK(!text.contains("Charger overview sheet"));
    CHECK(!text.contains("Safety summary 2024"));
    CHECK(!text.contains("Page 2"));
    const std::string notes = read_file(options.output_dir / "document.md");
    CHECK(notes.contains("* Removed 4 running header/footer lines"));
    CHECK(notes.contains("`Charger overview sheet`"));
    CHECK(notes.contains("`Safety summary 2024`"));
    // A header that differs on every page is not found by the ordinary rules.
    const auto plain = convert(tagged_options("tagged.pdf", "tags_artifacts_off", false));
    REQUIRE(plain.has_value());
    CHECK(plain->furniture.removed_lines < 4);
    // --keep-headers keeps them.
    ConvertOptions keep = tagged_options("tagged.pdf", "tags_artifacts_kept");
    keep.keep_furniture = true;
    REQUIRE(convert(keep).has_value());
    CHECK(all_section_text(keep.output_dir).contains("Charger overview sheet"));
}

TEST(tags_that_disagree_with_the_page_text_leave_it_to_the_ordinary_rules) {
    const auto with = convert(tagged_options("tagged_disagree.pdf", "tags_disagree"));
    REQUIRE(with.has_value());
    // Seven tables (text lying on one that the tags do not name; rows tagged in the wrong order; other text
    // stored in the middle of one; a short row whose cell lies between two columns; a cell over rows in a
    // short row; one column only; a table in a cell), a heading tag on a whole paragraph and a list item
    // in two parts: none is used. On page 2 the tree names one piece of text twice: that page is read without tags ...
    CHECK_EQ(with->tags.tables, std::size_t{0});
    CHECK_EQ(with->tags.tables_left, std::size_t{7});
    CHECK_EQ(with->tags.headings_left, std::size_t{1});
    CHECK_EQ(with->tags.items_left, std::size_t{1});
    CHECK_EQ(with->tags.list_items, std::size_t{0});
    CHECK(with->heading_source == HeadingSource::None);
    // ... so the text is exactly the text read without any tags, and no word is lost.
    ConvertOptions oa = tagged_options("tagged_disagree.pdf", "tags_disagree_a");
    ConvertOptions ob = tagged_options("tagged_disagree.pdf", "tags_disagree_b", false);
    REQUIRE(convert(oa).has_value());
    REQUIRE(convert(ob).has_value());
    const std::string ta = all_section_text(oa.output_dir), tb = all_section_text(ob.output_dir);
    const auto body = [](const std::string& t) {
        std::string out;
        for (std::size_t at = t.find("# Text\n"); at != std::string::npos; at = t.find("# Text\n", at + 1)) {
            out += t.substr(at, t.find("\n# ", at + 1) - at);
        }
        return out;
    };
    CHECK(body(ta) == body(tb));
    CHECK(ta.contains("stray"));
    CHECK(ta.contains("Item that is split"));
    CHECK(ta.contains("Bottom row"));
    CHECK(ta.contains("Left two"));
    CHECK(ta.contains("A note in the margin"));
    CHECK(ta.contains("Claimed twice"));
    CHECK(ta.contains("Stamp in the middle"));   // an artifact that is not at the edge of the page is text
    CHECK_EQ(with->tags.artifact_lines, std::size_t{0});
}

TEST(tags_auto_mode_reads_the_tags_only_where_they_pay_for_themselves) {
    std::string why;
    // Not tagged: nothing to read, nothing to say.
    CHECK(!should_read_tags(TagMode::Auto, false, HeadingQuality::Poor, why) && why.empty());
    // Tagged, and the headings found without the tags are poor (at any page count): read.
    CHECK(should_read_tags(TagMode::Auto, true, HeadingQuality::Poor, why) && why.empty());
    // Before the headings are known nothing is read, and nothing is said.
    CHECK(!should_read_tags(TagMode::Auto, true, HeadingQuality::Unknown, why) && why.empty());
    // Good headings need no help: the bookmarks give them, or the text does.
    CHECK(!should_read_tags(TagMode::Auto, true, HeadingQuality::GoodFromBookmarks, why));
    CHECK(why.contains("bookmarks"));
    CHECK(!should_read_tags(TagMode::Auto, true, HeadingQuality::Good, why));
    CHECK(why.contains("headings"));
    // On reads always, Off never.
    CHECK(should_read_tags(TagMode::On, true, HeadingQuality::Good, why) && why.empty());
    CHECK(!should_read_tags(TagMode::Off, true, HeadingQuality::Poor, why));

    // End to end: the default reads tagged.pdf (no bookmarks) ...
    ConvertOptions options = tagged_options("tagged.pdf", "tags_auto_read");
    options.tags = TagMode::Auto;
    const auto read = convert(options);
    REQUIRE(read.has_value());
    CHECK(read->tags.any());
    CHECK(!read->tags.unread);
    // ... and not tagged_bookmarks.pdf: its bookmarks give the headings, and the notes say so.
    ConvertOptions bookmarked = tagged_options("tagged_bookmarks.pdf", "tags_auto_bookmarks");
    bookmarked.tags = TagMode::Auto;
    const auto skipped = convert(bookmarked);
    REQUIRE(skipped.has_value());
    CHECK(!skipped->tags.any());
    CHECK(skipped->tags.unread);
    CHECK(skipped->heading_source == HeadingSource::Bookmark);
    CHECK(read_file(bookmarked.output_dir / "document.md")
              .contains("The PDF is tagged; its structure tags were not read (it has bookmarks, which give the headings)."));
    // --tags on reads them anyway; with bookmarks they stay the source of the headings.
    bookmarked = tagged_options("tagged_bookmarks.pdf", "tags_auto_bookmarks_on");
    const auto forced = convert(bookmarked);
    REQUIRE(forced.has_value());
    CHECK(forced->tags.any());
    CHECK(!forced->tags.unread);
    CHECK(forced->heading_source == HeadingSource::Bookmark);
    CHECK_EQ(forced->tags.tables, std::size_t{1});
    // A PDF without tags says nothing about tags.
    ConvertOptions untagged;
    untagged.input = fs::path(HTPD_TEST_DATA) / "sample.pdf";
    untagged.output_dir = fresh_temp_dir("tags_auto_untagged");
    const auto plain = convert(untagged);
    REQUIRE(plain.has_value());
    CHECK(!plain->tags.unread && !plain->tags.any());
    CHECK(!read_file(untagged.output_dir / "document.md").contains("structure tags"));
}

TEST(tags_figure_takes_the_caption_before_it_or_its_alternate_text) {
    PageText page;
    page.index = 0;
    page.width = 612;
    page.height = 792;
    auto& nodes = page.tags.nodes;
    nodes.resize(5);
    nodes[0].type = "Document";
    nodes[0].kids = {{1, -1}, {2, -1}, {3, -1}, {4, -1}};
    nodes[1].type = "Caption";   // stands before the figure it belongs to
    nodes[1].parent = 0;
    nodes[1].kids = {{-1, 10}};
    nodes[2].type = "Figure";
    nodes[2].parent = 0;
    nodes[2].kids = {{-1, 11}};
    nodes[3].type = "Figure";    // no caption: its alternate text
    nodes[3].parent = 0;
    nodes[3].alt = "Chart of the supply voltage";
    nodes[3].kids = {{-1, 12}};
    nodes[4].type = "Figure";    // nothing drawn for it
    nodes[4].parent = 0;
    nodes[4].kids = {{-1, 13}};
    page.tags.roots = {0};
    page.tags.objects = {{11, Box{72, 100, 200, 180}, TagObject::Kind::Image},
                         {12, Box{72, 300, 200, 380}, TagObject::Kind::Path}};
    float x = 72;
    for (const char c : std::string_view("Cap")) {
        Glyph g;
        g.cp = static_cast<char32_t>(c);
        g.x0 = x;
        g.x1 = x += 6;
        g.y0 = 80;
        g.y1 = 90;
        g.baseline = 88;
        g.origin_x = g.x0;
        g.size = 10;
        g.mcid = 10;
        page.glyphs.push_back(g);
    }
    const std::vector<TagFigure> figures = tagged_figures(page);
    REQUIRE(figures.size() == 2);
    CHECK(figures[0].caption == "Cap" && figures[0].has_caption);
    CHECK(figures[0].picture);
    CHECK(figures[0].box.y0 == 100.0f);
    CHECK(figures[1].caption == "Chart of the supply voltage" && !figures[1].has_caption);
    CHECK(!figures[1].picture);   // a drawing of shapes
}

TEST(tags_do_nothing_to_a_pdf_without_tags) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "sample.pdf";
    options.output_dir = fresh_temp_dir("tags_untagged");
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK(!report->tags.any());
    CHECK(!read_file(options.output_dir / "document.md").contains("Structure from PDF tags"));
}

TEST(tags_artifacts_become_patterns_of_removed_furniture) {
    FurnitureReport report;
    const std::vector<ArtifactLine> lines = {{0, true, "ACME Manual"}, {1, true, "ACME Manual"}, {0, false, "Page 1"},
                                             {1, false, "Page 2"},     {2, false, "Page 3"}};
    add_artifacts(report, lines, 3);
    CHECK_EQ(report.removed_lines, std::size_t{5});
    REQUIRE(report.patterns.size() == 2);
    CHECK(report.patterns[0].top);   // headers first
    CHECK_EQ(report.patterns[0].pages, std::size_t{2});
    CHECK_EQ(report.patterns[1].pages, std::size_t{3});
    CHECK_EQ(report.patterns[1].variants, std::size_t{1});   // "Page 1", "Page 2", "Page 3": digits do not count
    CHECK(report.patterns[1].page_text[2] == "Page 3");
}

TEST(tags_figures_from_the_tags_add_a_caption_and_a_figure_the_rules_missed) {
    std::vector<Figure> found = {Figure{0, Box{72, 100, 300, 220}, Figure::Kind::Drawing, "", 0}};
    const std::vector<TagFigure> tagged = {
        TagFigure{Box{72, 105, 300, 215}, false, "Power path", true},          // the same drawing: gets the caption
        TagFigure{Box{72, 300, 250, 400}, true, "A photo", true},              // not found by the rules: added
        TagFigure{Box{72, 450, 90, 458}, true, "icon", true},                  // an icon: not a figure
        TagFigure{Box{72, 5, 300, 40}, true, "logo", true}};                   // in the page margin: not a figure
    const std::size_t used = merge_tag_figures(found, tagged, 0, 612, 792, 0.07);
    CHECK_EQ(used, std::size_t{2});
    REQUIRE(found.size() == 2);
    CHECK(found[0].caption == "Power path");
    CHECK(found[1].caption == "A photo");
    CHECK(found[1].kind == Figure::Kind::Picture);
    // A caption the rules found stays.
    std::vector<Figure> named = {Figure{0, Box{72, 100, 300, 220}, Figure::Kind::Drawing, "Figure 1. Clock", 0}};
    CHECK_EQ(merge_tag_figures(named, tagged, 0, 612, 792, 0.07), std::size_t{1});   // only the photo is new
    CHECK(named[0].caption == "Figure 1. Clock");
}

// ---- style sheet, producer habits, the tag gate (S2) -----------------------------

namespace {

StyleSheet sheet_of(const std::vector<Line>& lines, int pages, Producer producer = Producer::Unknown) {
    std::vector<std::vector<Line>> by_page(static_cast<std::size_t>(pages));
    for (const Line& l : lines) by_page[static_cast<std::size_t>(l.page)].push_back(l);
    const std::vector<float> heights(static_cast<std::size_t>(pages), 792.0f);
    StyleOptions options;
    options.page_count = static_cast<std::size_t>(pages);
    return build_style_sheet(by_page, heights, {}, producer, options);
}

Line coloured(Line line, std::uint32_t color) {
    line.color = color;
    return line;
}

// Five lines of body text under a heading.
void add_body(std::vector<Line>& lines, int page, float& y, int count = 5) {
    for (int k = 0; k < count; ++k) {
        lines.push_back(make_line(page, "Body line " + std::to_string(k + 1) + " of the text under the heading above", y));
        y += 14;
    }
    y += 12;
}

}  // namespace

TEST(order_a_paragraph_is_read_to_its_end_before_what_stands_at_the_page_break) {
    // Body text under blue headings: the sheet knows both.
    std::vector<Line> known;
    for (int p = 0; p < 4; ++p) {
        float y = 100;
        known.push_back(coloured(make_line(p, "Heading " + std::string(1, static_cast<char>('A' + p)), y), 0x1A33B3));
        y += 16;
        add_body(known, p, y);
    }
    const StyleSheet sheet = sheet_of(known, 4);
    REQUIRE(sheet.role_of(known[0]) == Role::Heading && sheet.role_of(known[1]) == Role::Body);

    Line row = make_line(1, "Current 32 A", 80, 8);
    row.gaps = {7, 10};
    const std::vector<Line> stored = {
        make_line(0, "The paragraph before this one ends here.", 100),
        make_line(0, "The current of the charger is measured", 114, 10, false, 84),
        make_line(0, "by the controller, which compares its value", 128),
        make_line(0, "7 A footnote in small type.", 700, 7),
        make_line(1, "Table 1. The limits of the charger", 60, 8),
        row,
        make_line(1, "with the limit of the table and switches off", 130),
        make_line(1, "the contactor when it is too high.", 144),
        make_line(1, "The next paragraph begins here, set in", 158, 10, false, 84),
        make_line(1, "at its first line.", 172),
    };
    const auto read = [&](std::vector<Line> lines, std::size_t joined) {
        CHECK_EQ(join_over_breaks(lines, sheet, 1.4f), joined);
        return line_texts(lines);
    };
    std::vector<std::string> wanted;
    for (const std::size_t i : {0, 3, 1, 2, 6, 7, 4, 5, 8, 9}) wanted.push_back(stored[i].text);
    CHECK(read(stored, 1) == wanted);

    std::vector<Line> large = stored;   // a caption as large as the text
    large[4] = make_line(1, "Table 1. The limits of the charger and", 60);
    large[5] = make_line(1, "of its cables, all of them.", 74);
    wanted[6] = large[4].text;
    wanted[7] = large[5].text;
    CHECK(read(large, 1) == wanted);

    // A line full of links has the letters of a heading: in the middle of a sentence it belongs to the paragraph.
    std::vector<Line> links = stored;
    links[7] = coloured(links[7], 0x1A33B3);
    links.insert(links.begin() + 2, make_line(0, "in the plug and in the cable, and then", 128));
    links[1] = coloured(links[1], 0x1A33B3);
    links[3].baseline = 142;
    wanted.clear();
    for (const std::size_t i : {0, 4, 1, 2, 3, 7, 8, 5, 6, 9, 10}) wanted.push_back(links[i].text);
    CHECK(read(links, 1) == wanted);
    links[7].text += ".";   // after the end of a sentence it is a heading
    wanted.clear();
    for (const std::size_t i : {0, 4, 1, 2, 3, 7, 5, 6, 8, 9, 10}) wanted.push_back(links[i].text);
    CHECK(read(links, 1) == wanted);

    links = stored;                                                       // small print is not followed
    links[8] = make_line(1, "a the values at 25 degrees and", 158, 7);
    links[7].text = "the contactor when it is too high";
    wanted.clear();
    for (const std::size_t i : {0, 3, 1, 2, 6, 7, 4, 5, 8, 9}) wanted.push_back(links[i].text);
    CHECK(read(links, 1) == wanted);

    // Where the sentence is not certain to go on there, everything stays as the PDF has it.
    const auto stays = [&](std::size_t line, const char* text) {
        std::vector<Line> lines = stored;
        lines[line] = make_line(lines[line].page, text, lines[line].baseline, lines[line].size, false, lines[line].x0);
        return read(lines, 0) == line_texts(lines);
    };
    CHECK(stays(2, "by the controller. It compares its value."));       // a full stop
    CHECK(stays(2, "by the controller and its"));                       // "with" had room in the line
    CHECK(stays(2, "contr.oller.compares.its.value.exactly.so"));       // no text: names in a list
    CHECK(stays(6, "With the limit of the table it switches off"));     // another sentence
    CHECK(stays(6, "#define LIMIT_OF_TABLE 32 with a comment"));
    std::vector<Line> lines = stored;
    lines[3] = coloured(make_line(1, "Heading E", 40), 0x1A33B3);        // a heading between
    CHECK(read(lines, 0) == line_texts(lines));
    lines = stored;
    lines[3] = make_line(0, "limit_of_table, limit_of_charger", 142, 8);   // right below the text: its next line
    CHECK(read(lines, 0) == line_texts(lines));
    lines = stored;
    lines[5].baseline = 118;                                              // right above the text: a listing goes on
    CHECK(read(lines, 0) == line_texts(lines));
    lines = stored;
    lines[1].baseline = 107;
    lines[2].baseline = 160;                                              // a line that stands alone is no paragraph
    CHECK(read(lines, 0) == line_texts(lines));
    lines = stored;
    lines[0].baseline = 60;
    lines[1] = make_line(0, "Notes of the table", 114, 10, false, 84);   // short lines, and full ones on the next page
    lines[2] = make_line(0, "4 Depends on the charger", 128);
    CHECK(read(lines, 0) == line_texts(lines));
    lines = stored;
    for (std::size_t i = 4; i < lines.size(); ++i) lines[i].page = 2;     // a page lies between
    CHECK(read(lines, 0) == line_texts(lines));
    // A paragraph that came over a page break already: the note below it stays, or it would cut the paragraph there.
    lines = stored;
    lines[0] = make_line(0, "The paragraph before this one goes on to the", 100);
    for (Line& l : lines) l.page += 1;
    lines[0].page = 0;
    lines[1].x0 = 72;
    wanted.clear();
    for (const std::size_t i : {0, 1, 2, 3, 6, 7, 4, 5, 8, 9}) wanted.push_back(lines[i].text);
    CHECK(read(lines, 1) == wanted);
}

TEST(styles_a_size_beyond_all_paper_is_no_small_print) {
    std::vector<Line> lines;
    for (int p = 0; p < 4; ++p) {
        lines.push_back(make_line(p, "A line of a damaged PDF", 100, 9e7f));   // 90 million points
        float y = 130;
        add_body(lines, p, y);
    }
    const StyleSheet sheet = sheet_of(lines, 4);
    REQUIRE(sheet.body >= 0);
    CHECK_EQ(std::ranges::max(sheet.styles, {}, &Style::size2).size2, 4095);
}

TEST(styles_a_heading_that_differs_only_by_colour_is_found) {
    std::vector<Line> lines;
    const char* heads[] = {"Overview", "Operation", "Maintenance", "Warranty", "Transport", "Storage", "Disposal", "Contact"};
    for (int p = 0; p < 4; ++p) {
        float y = 100;
        for (int k = 0; k < 2; ++k) {
            lines.push_back(coloured(make_line(p, heads[p * 2 + k], y), 0x1A33B3));   // same font, size and weight as the text
            y += 16;
            add_body(lines, p, y);
        }
    }
    const StyleSheet sheet = sheet_of(lines, 4);
    REQUIRE(sheet.body >= 0);
    CHECK_EQ(sheet.heading_level(lines[0]), 1);
    CHECK_EQ(sheet.heading_level(lines[1]), 0);
    const auto notes = sheet.describe({});
    REQUIRE(notes.size() == 2);
    CHECK(notes[0].starts_with("body: "));
    CHECK(notes[1].starts_with("heading 1: ") && notes[1].contains("#1A33B3") && notes[1].contains("8 lines"));

    HeadingOptions with;
    with.styles = &sheet;
    const HeadingResult found = detect_headings(lines, {}, {}, with);
    CHECK_EQ(found.headings.size(), std::size_t{8});
    CHECK(titles(found.headings).front() == "Overview" && titles(found.headings).back() == "Contact");
    // The ordinary rules alone see nothing: same size, same weight.
    CHECK_EQ(detect_headings(lines, {}, {}).headings.size(), std::size_t{0});
}

TEST(styles_a_piece_of_a_reference_is_no_heading) {
    // Links stand out in the list of references like headings: blue lines, alone before other lines.
    std::vector<Line> lines;
    const char* blue[] = {"Overview", "10.1001/jama.2021.36] [Medline: 34851400]", "Maintenance [draft]",
                          "Health Office. URL: https://example.org/files/report", "Transport",
                          "2020;4:21 [Full text] [doi: 10.22454/126466]", "Disposal", "DOI: 10.1186/s12909-021-02719"};
    for (int p = 0; p < 4; ++p) {
        float y = 100;
        for (int k = 0; k < 2; ++k) {
            lines.push_back(coloured(make_line(p, blue[p * 2 + k], y), 0x1A33B3));
            y += 16;
            add_body(lines, p, y);
        }
    }
    const StyleSheet sheet = sheet_of(lines, 4);
    HeadingOptions with;
    with.styles = &sheet;
    CHECK(titles(detect_headings(lines, {}, {}, with).headings) ==
          (std::vector<std::string>{"Overview", "Maintenance [draft]", "Transport", "Disposal"}));
}

TEST(styles_a_heading_that_differs_only_by_weight_is_found) {
    std::vector<Line> lines;
    const char* heads[] = {"Overview", "Operation", "Maintenance", "Warranty"};
    for (int p = 0; p < 4; ++p) {
        float y = 100;
        lines.push_back(make_line(p, heads[p], y, 10, true));
        y += 16;
        add_body(lines, p, y);
    }
    const StyleSheet sheet = sheet_of(lines, 4);
    HeadingOptions with;
    with.styles = &sheet;
    CHECK_EQ(detect_headings(lines, {}, {}, with).headings.size(), std::size_t{4});
    CHECK_EQ(detect_headings(lines, {}, {}).headings.size(), std::size_t{0});
}

TEST(styles_a_whole_line_of_emphasis_inside_a_sentence_is_no_heading) {
    // A name in bold fills a line of its own by chance: the sentence goes on from the line above and into the one below.
    const auto pages = [](float gap, const char* above) {
        std::vector<Line> lines;
        for (int p = 0; p < 4; ++p) {
            float y = 100;
            for (int k = 0; k < 2; ++k) {
                add_body(lines, p, y, 9);
                lines.push_back(make_line(p, above, y));
                y += gap;
                lines.push_back(make_line(p, "The Standards for Reporting Diagnostic Studies", y, 10, true));
                y += 14;
                lines.push_back(make_line(p, "and was approved by the committee of the hospital.", y));
                y += 26;
            }
        }
        return lines;
    };
    const auto level = [&](const std::vector<Line>& lines) { return sheet_of(lines, 4).heading_level(lines[10]); };
    CHECK_EQ(level(pages(14, "This study followed all the steps that are part of")), 0);
    // The same lines are headings where the sentence above is over, or where they stand apart.
    CHECK_EQ(level(pages(14, "This study followed all the steps.")), 1);
    CHECK_EQ(level(pages(14, "This study followed all the steps.⁽¹⁷⁾")), 1);
    CHECK_EQ(level(pages(26, "This study followed all the steps that are part of")), 1);
}

TEST(styles_a_heading_before_small_print_is_a_heading_too) {
    // An article: the abstract and the references are set smaller than the text, and their headings look like all others.
    const auto pages = [](int rows) {
        std::vector<Line> lines;
        const char* heads[] = {"ABSTRACT", "KEYWORDS", "INTRODUCTION", "METHODS", "RESULTS", "DISCUSSION", "REFERENCES", "CONTRIBUTIONS"};
        for (int p = 0; p < 4; ++p) {
            float y = 100;
            for (int k = 0; k < 2; ++k) {
                lines.push_back(make_line(p, heads[p * 2 + k], y, 10, true));
                y += 16;
                if (p == 1 || p == 2) {
                    add_body(lines, p, y, 14);
                    continue;
                }
                for (int i = 0; i < rows; ++i, y += 10) {
                    lines.push_back(make_line(p, "Small print number " + std::to_string(i) + " of an abstract or a list of references", y, 8));
                }
                y += 12;
            }
        }
        return lines;
    };
    const std::vector<Line> article = pages(10);
    const StyleSheet sheet = sheet_of(article, 4);
    CHECK(sheet.role_of(article[1]) != Role::Body);
    CHECK_EQ(sheet.heading_level(article[0]), 1);
    // Single small lines are no text that a heading leads to: labels in a figure, the names below a title.
    const std::vector<Line> labels = pages(1);
    CHECK_EQ(sheet_of(labels, 4).heading_level(labels[0]), 0);
}

TEST(styles_headings_that_the_bookmarks_leave_out_are_added) {
    const auto pages = [](std::initializer_list<const char*> heads) {
        std::vector<Line> lines;
        int k = 0;
        for (const char* head : heads) {
            float y = 100 + 300 * static_cast<float>(k % 2);
            lines.push_back(make_line(k / 2, head, y, 10, true));
            y += 16;
            add_body(lines, k++ / 2, y, 8);
        }
        return lines;
    };
    const auto found = [](const std::vector<Line>& lines, std::initializer_list<std::pair<const char*, int>> bookmarks) {
        std::vector<OutlineEntry> outline;
        for (const auto& [title, page] : bookmarks) outline.push_back({title, 2, page, {}, {}});
        const StyleSheet sheet = sheet_of(lines, 4);
        HeadingOptions with;
        with.styles = &sheet;
        return detect_headings(lines, outline, std::vector<Affine>(4), with).headings;
    };
    // The bookmarks name three of the eight headings. The others look the same.
    const std::vector<Line> lines = pages({"Introduction", "Methods", "Design", "Setting", "Analysis", "Results", "Harms", "Discussion"});
    const std::vector<Heading> all = found(lines, {{"Introduction", 0}, {"Design", 1}, {"Analysis", 2}});
    CHECK(titles(all) == (std::vector<std::string>{"Introduction", "Methods", "Design", "Setting", "Analysis", "Results", "Harms", "Discussion"}));
    CHECK(std::ranges::all_of(all, [](const Heading& h) { return h.level == 2; }));
    // Two are too few to know the style by. One of the three stands in another style here.
    std::vector<Line> mixed = lines;
    mixed[0].size = 14;
    CHECK_EQ(found(mixed, {{"Introduction", 0}, {"Design", 1}, {"Analysis", 2}}).size(), std::size_t{3});
    // A heading directly above the next one ("Methods", "Design") is one, but "CHAPTER" and "TWO" on two lines above the
    // title of the chapter are its number.
    REQUIRE(lines[9].text == "Methods" && lines[18].text == "Design");
    std::vector<Line> direct = lines;
    direct.erase(direct.begin() + 10, direct.begin() + 18);
    CHECK(titles(found(direct, {{"Introduction", 0}, {"Design", 1}, {"Analysis", 2}})) == titles(all));
    std::vector<Line> chapters = lines;
    const float y = lines[18].baseline;
    chapters.insert(chapters.begin() + 18, {make_line(1, "CHAPTER", y - 60, 8), make_line(1, "TWO", y - 40, 10, true)});
    CHECK(titles(found(chapters, {{"Introduction", 0}, {"Design", 1}, {"Analysis", 2}})) == titles(all));
    // A heading of two lines of which a bookmark names the second: this line belongs to one heading only.
    std::vector<Line> two = lines;
    two.insert(two.begin() + 18, make_line(1, "Rules of the", y - 14, 10, true));
    const std::vector<Heading> once = found(two, {{"Introduction", 0}, {"Design", 1}, {"Analysis", 2}});
    REQUIRE(once.size() >= 3);
    for (std::size_t i = 1; i < once.size(); ++i) CHECK(once[i - 1].line_index + once[i - 1].line_count <= once[i].line_index);
    // A word that comes again and again is a label, and so is what stands above the first of these headings.
    const std::vector<Line> labels = pages({"Original article", "Introduction", "Note", "Design", "Note", "Analysis", "Note", "Results"});
    CHECK(titles(found(labels, {{"Introduction", 0}, {"Design", 1}, {"Analysis", 2}})) ==
          (std::vector<std::string>{"Introduction", "Design", "Analysis", "Results"}));
    // The printed table of contents is no section: its title is left out of the bookmarks on purpose.
    const std::vector<Line> printed = pages({"Introduction", "Contents", "Design", "Table of Contents", "Analysis", "Results"});
    CHECK(titles(found(printed, {{"Introduction", 0}, {"Design", 1}, {"Analysis", 2}})) ==
          (std::vector<std::string>{"Introduction", "Design", "Analysis", "Results"}));
}

TEST(styles_two_heading_levels_of_one_size_keep_the_order_they_come_in) {
    // Level 1 and level 2 differ by colour only; a level 1 heading is directly followed by a level 2 one.
    std::vector<Line> lines;
    const char* top[] = {"Overview", "Operation", "Maintenance", "Warranty"};
    const char* sub[] = {"Purpose", "Start up", "Cleaning", "Terms"};
    for (int p = 0; p < 4; ++p) {
        float y = 100;
        lines.push_back(coloured(make_line(p, top[p], y), 0xB31A33));
        y += 18;
        lines.push_back(coloured(make_line(p, sub[p], y), 0x1AB333));
        y += 16;
        add_body(lines, p, y);
        lines.push_back(coloured(make_line(p, std::string("More ") + sub[p], y), 0x1AB333));
        y += 16;
        add_body(lines, p, y);
    }
    const StyleSheet sheet = sheet_of(lines, 4);
    CHECK_EQ(sheet.heading_level(lines[0]), 1);
    CHECK_EQ(sheet.heading_level(lines[1]), 2);
    HeadingOptions with;
    with.styles = &sheet;
    const HeadingResult found = detect_headings(lines, {}, {}, with);
    REQUIRE(found.headings.size() == 12);
    CHECK_EQ(found.headings[0].level, 1);
    CHECK_EQ(found.headings[1].level, 2);
}

TEST(styles_bold_and_regular_headings_of_the_same_size_are_two_levels) {
    std::vector<Line> lines;
    for (int p = 0; p < 4; ++p) {
        float y = 100;
        lines.push_back(make_line(p, "Chapter heading " + std::to_string(p), y, 12, true));
        y += 20;
        lines.push_back(coloured(make_line(p, "Section heading " + std::to_string(p), y, 12), 0x1A33B3));
        y += 18;
        add_body(lines, p, y);
        lines.push_back(coloured(make_line(p, "Next section heading " + std::to_string(p), y, 12), 0x1A33B3));
        y += 18;
        add_body(lines, p, y);
    }
    const StyleSheet sheet = sheet_of(lines, 4);
    HeadingOptions with;
    with.styles = &sheet;
    const HeadingResult found = detect_headings(lines, {}, {}, with);
    REQUIRE(found.headings.size() == 12);
    CHECK_EQ(found.headings[0].level, 1);
    CHECK_EQ(found.headings[1].level, 2);
    CHECK_EQ(found.headings[2].level, 2);
}

TEST(styles_a_caption_style_is_never_a_heading) {
    CHECK(starts_like_caption("Figure 3"));
    CHECK(starts_like_caption("Figure 12. Block diagram"));
    CHECK(starts_like_caption("Fig. 2.1: Timing"));
    CHECK(starts_like_caption("Table 4-2 Limits"));
    CHECK(starts_like_caption("Table A-1: Pins"));
    CHECK(!starts_like_caption("Table of contents"));
    CHECK(!starts_like_caption("Figures of merit"));
    CHECK(!starts_like_caption("Tablet 3 is broken"));
    CHECK(!starts_like_caption("Figure"));

    std::vector<Line> lines;
    for (int p = 0; p < 4; ++p) {
        float y = 100;
        lines.push_back(make_line(p, "Figure " + std::to_string(p + 1) + ": Block diagram of the power path", y, 10, true));
        y += 16;
        add_body(lines, p, y);
        lines.push_back(make_line(p, "Table " + std::to_string(p + 1) + ": Limits of the supply", y, 10, true));
        y += 16;
        add_body(lines, p, y);
    }
    const StyleSheet sheet = sheet_of(lines, 4);
    CHECK(sheet.role_of(lines[0]) == Role::Caption);
    CHECK_EQ(sheet.heading_level(lines[0]), 0);
    HeadingOptions with;
    with.styles = &sheet;
    CHECK_EQ(detect_headings(lines, {}, {}, with).headings.size(), std::size_t{0});
}

TEST(styles_a_header_that_changes_on_every_page_is_page_furniture) {
    const char* header[] = {"Power stage", "Vehicle interface", "Safety limits", "Thermal design",
                            "Cable losses", "Contactor wear", "Service plan", "Warranty terms"};
    std::vector<std::vector<Line>> pages(8);
    const std::vector<float> heights(8, 792.0f);
    std::vector<Line> flat;
    for (int p = 0; p < 8; ++p) {
        pages[static_cast<std::size_t>(p)].push_back(make_line(p, header[p], 36, 8));
        float y = 200;
        add_body(pages[static_cast<std::size_t>(p)], p, y, 6);
    }
    for (const auto& page : pages) flat.insert(flat.end(), page.begin(), page.end());
    const StyleSheet sheet = sheet_of(flat, 8);
    CHECK(sheet.role_of(pages[0][0]) == Role::Furniture);

    auto plain = pages;
    CHECK_EQ(remove_furniture(plain, heights).removed_lines, std::size_t{0});   // nothing repeats
    FurnitureOptions options;
    options.styles = &sheet;
    const FurnitureReport report = remove_furniture(pages, heights, options);
    CHECK_EQ(report.removed_lines, std::size_t{8});
    REQUIRE(report.patterns.size() == 1);
    CHECK_EQ(report.patterns[0].variants, std::size_t{8});
    CHECK_EQ(pages[3].size(), std::size_t{6});

    // A title in a larger type than the text, on every page (a slide deck) is a title, not a header.
    std::vector<std::vector<Line>> slides(8);
    std::vector<Line> slide_lines;
    for (int p = 0; p < 8; ++p) {
        slides[static_cast<std::size_t>(p)].push_back(make_line(p, header[p], 50, 24));
        float y = 200;
        add_body(slides[static_cast<std::size_t>(p)], p, y, 6);
        slide_lines.insert(slide_lines.end(), slides[static_cast<std::size_t>(p)].begin(), slides[static_cast<std::size_t>(p)].end());
    }
    const StyleSheet slide_sheet = sheet_of(slide_lines, 8);
    options.styles = &slide_sheet;
    CHECK_EQ(remove_furniture(slides, heights, options).removed_lines, std::size_t{0});
}

TEST(styles_the_producer_is_read_from_creator_and_producer) {
    CHECK(classify_producer("", "") == Producer::Unknown);
    CHECK(classify_producer("Writer", "LibreOffice 24.2") == Producer::LibreOffice);
    CHECK(classify_producer("Microsoft\xC2\xAE Word 2016", "Microsoft\xC2\xAE Word 2016") == Producer::Word);
    CHECK(classify_producer("LaTeX with hyperref", "XeTeX 0.99999") == Producer::LaTeX);
    CHECK(classify_producer("", "pdfTeX-1.40.25") == Producer::LaTeX);
    CHECK(classify_producer("Mozilla/5.0 (X11) AppleWebKit/537.36 HeadlessChrome/153.0.0.0 Safari/537.36", "Skia/PDF m153") == Producer::Chrome);
    CHECK(classify_producer("wkhtmltopdf 0.12.6", "Qt 4.8.7") == Producer::Wkhtmltopdf);
    CHECK(classify_producer("Adobe InDesign 19.0 (Macintosh)", "Adobe PDF Library 17.0") == Producer::InDesign);
    CHECK(classify_producer("", "ReportLab PDF Library - www.reportlab.com") == Producer::Other);
}

TEST(latex_a_chapter_line_and_its_title_are_one_heading) {
    std::vector<Line> lines;
    const char* titles_of[] = {"Introduction", "Method", "Results"};
    for (int c = 0; c < 3; ++c) {
        float y = 100;
        lines.push_back(make_line(c, "Chapter " + std::to_string(c + 1), y, 17, true));
        y += 40;
        lines.push_back(make_line(c, titles_of[c], y, 25, true));
        y += 50;
        lines.push_back(make_line(c, std::to_string(c + 1) + ".1 Scope", y, 14, true));
        y += 22;
        add_body(lines, c, y);
        lines.push_back(make_line(c, std::to_string(c + 1) + ".2 Terms", y, 14, true));
        y += 22;
        add_body(lines, c, y);
    }
    HeadingOptions latex;
    latex.producer = Producer::LaTeX;
    const HeadingResult with = detect_headings(lines, {}, {}, latex);
    REQUIRE(with.headings.size() == 9);
    CHECK_EQ(with.headings[0].title, std::string("Chapter 1 Introduction"));
    CHECK_EQ(with.headings[0].number, std::string("1"));
    CHECK_EQ(with.headings[0].level, 1);
    CHECK_EQ(with.headings[1].title, std::string("1.1 Scope"));
    CHECK_EQ(with.headings[1].level, 2);
    // The same lines from another producer: the chapter line stays alone.
    const HeadingResult plain = detect_headings(lines, {}, {});
    CHECK_EQ(plain.headings[0].title, std::string("Chapter 1"));
}

TEST(chrome_header_and_footer_of_the_print_template_are_taken_out_of_one_page) {
    // The address and the count stand on one baseline: one line with a wide gap.
    const auto page_of = [](int n, int total, bool with_url) {
        std::vector<Line> page;
        page.push_back(make_line(0, "10/24/26, 5:10 AM Charger status page", 30, 8));
        page.push_back(make_line(0, "Charger status", 100, 18, true));
        page.push_back(make_line(0, "The controller supervises the power stage.", 130));
        const std::string count = std::to_string(n) + "/" + std::to_string(total);
        page.push_back(make_line(0, with_url ? "https://example.org/status " + count : count, 770, 8));
        return page;
    };
    const std::vector<float> heights(1, 792.0f);
    FurnitureOptions chrome;
    chrome.producer = Producer::Chrome;

    std::vector<std::vector<Line>> one = {page_of(1, 1, false)};
    const FurnitureReport report = remove_furniture(one, heights, chrome);
    CHECK_EQ(report.removed_lines, std::size_t{2});
    REQUIRE(report.patterns.size() == 2);
    CHECK(report.patterns[0].top && report.patterns[0].sample == "10/24/26, 5:10 AM Charger status page");
    CHECK(!report.patterns[1].top && report.patterns[1].sample == "1/1");
    CHECK_EQ(one[0].size(), std::size_t{2});
    // The address in front of the count is the footer too.
    std::vector<std::vector<Line>> joined = {page_of(1, 1, true)};
    CHECK_EQ(remove_furniture(joined, heights, chrome).removed_lines, std::size_t{2});

    // Any other producer: one page stays as it is.
    std::vector<std::vector<Line>> other = {page_of(1, 1, true)};
    CHECK_EQ(remove_furniture(other, heights).removed_lines, std::size_t{0});
    // A count that is not "this page of all pages" is no template: only the header, whose date and time are complete.
    std::vector<std::vector<Line>> wrong = {page_of(2, 5, true)};
    CHECK_EQ(remove_furniture(wrong, heights, chrome).removed_lines, std::size_t{1});
    // Without a date in front of the title and with a wrong count nothing is taken.
    std::vector<std::vector<Line>> neither = {page_of(2, 5, true)};
    neither[0].front().text = "Charger status page";
    CHECK_EQ(remove_furniture(neither, heights, chrome).removed_lines, std::size_t{0});
}

TEST(tags_the_headings_are_judged_by_the_size_of_the_document) {
    const auto result = [](std::initializer_list<int> levels, HeadingSource source = HeadingSource::FontSize) {
        HeadingResult r;
        r.source = source;
        for (const int level : levels) {
            Heading h;
            h.level = level;
            r.headings.push_back(h);
        }
        return r;
    };
    CHECK(assess_headings(result({}), 1) == HeadingQuality::Poor);
    CHECK(assess_headings(result({1}), 2) == HeadingQuality::Good);
    CHECK(assess_headings(result({1}), 3) == HeadingQuality::Poor);            // few for the pages
    CHECK(assess_headings(result({1, 2}), 3) == HeadingQuality::Good);
    CHECK(assess_headings(result({1, 2, 2}), 300) == HeadingQuality::Poor);   // three headings in 300 pages
    CHECK(assess_headings(result({1, 2, 2, 1, 2, 2, 1, 2, 2, 1, 2, 2, 1, 2, 2, 1, 2, 2, 1, 2, 2, 1}), 300) == HeadingQuality::Good);
    CHECK(assess_headings(result({1, 1, 1, 1, 1, 1, 1, 1, 1, 1}), 100) == HeadingQuality::Poor);   // flat in a long text
    CHECK(assess_headings(result({1, 1, 1, 1, 1, 1, 1, 1, 1, 1}), 10) == HeadingQuality::Good);    // a slide deck
    CHECK(assess_headings(result({1, 2, 2}, HeadingSource::Bookmark), 10) == HeadingQuality::GoodFromBookmarks);
}

TEST(tags_the_gate_reads_the_tags_only_when_the_headings_are_poor) {
    // tagged.pdf: its headings are set in the body font, nothing but the tags finds them -> read.
    ConvertOptions poor = tagged_options("tagged.pdf", "tags_gate_poor");
    poor.tags = TagMode::Auto;
    const auto read = convert(poor);
    REQUIRE(read.has_value());
    CHECK(read->tags.any() && !read->tags.unread);
    CHECK(read->heading_source == HeadingSource::Tags);
    // tagged_styled.pdf: the headings are bold and larger, found without the tags -> not read, and the notes say why.
    ConvertOptions good = tagged_options("tagged_styled.pdf", "tags_gate_good");
    good.tags = TagMode::Auto;
    const auto skipped = convert(good);
    REQUIRE(skipped.has_value());
    CHECK(!skipped->tags.any() && skipped->tags.unread);
    CHECK(skipped->heading_source != HeadingSource::Tags);
    CHECK(read_file(good.output_dir / "document.md").contains("the headings found without them are good"));
    // On reads them anyway.
    good = tagged_options("tagged_styled.pdf", "tags_gate_good_on");
    const auto forced = convert(good);
    REQUIRE(forced.has_value());
    CHECK(forced->tags.any());
    CHECK(forced->heading_source == HeadingSource::Tags);
}

TEST(tags_the_title_element_names_a_document_that_has_no_title) {
    // tagged_styled.pdf has no /Title; the largest type on its first page is a name, not the title.
    ConvertOptions off = tagged_options("tagged_styled.pdf", "tags_title_off", false);
    const auto without = convert(off);
    REQUIRE(without.has_value());
    CHECK_EQ(without->title, std::string("ACME POWER"));
    ConvertOptions on = tagged_options("tagged_styled.pdf", "tags_title_on");
    const auto with = convert(on);
    REQUIRE(with.has_value());
    CHECK_EQ(with->title, std::string("Charger overview sheet"));
}

TEST(tags_deeper_headings_go_under_shallow_bookmarks_when_the_style_sheet_agrees) {
    std::vector<Line> lines;
    float y = 100;
    const auto heading = [&](const char* text, float size, int tag_level) {
        Line l = make_line(0, text, y, size, true);
        l.tag = 1 + static_cast<std::int32_t>(lines.size());
        l.tag_heading = static_cast<std::uint8_t>(tag_level);
        lines.push_back(std::move(l));
        y += size + 8;
        add_body(lines, 0, y, 3);
    };
    heading("2 Supply", 16, 1);
    heading("Limits", 12, 2);
    heading("Contactor", 12, 2);
    heading("3 Faults", 16, 1);
    heading("Reset", 12, 2);
    heading("Service", 12, 2);
    heading("4 Warranty", 16, 1);
    heading("Terms", 12, 2);
    heading("Claims", 12, 2);
    // A tag heading in the body type: the style sheet does not agree.
    Line odd = make_line(0, "Odd one", y);
    odd.tag = 99;
    odd.tag_heading = 2;
    lines.push_back(odd);
    y += 14;
    add_body(lines, 0, y, 3);

    const StyleSheet sheet = sheet_of(lines, 1);
    const std::vector<OutlineEntry> outline = {{"2 Supply", 1, 0, {}, {}}, {"3 Faults", 1, 0, {}, {}}, {"4 Warranty", 1, 0, {}, {}}};
    const std::vector<Affine> transforms(1);
    HeadingOptions options;
    options.styles = &sheet;
    const HeadingResult result = detect_headings(lines, outline, transforms, options);
    CHECK(result.source == HeadingSource::Bookmark);
    CHECK_EQ(result.tags_added, std::size_t{6});
    const std::vector<std::string> expected = {"2 Supply", "Limits", "Contactor", "3 Faults", "Reset", "Service",
                                               "4 Warranty", "Terms", "Claims"};
    REQUIRE(titles(result.headings) == expected);
    CHECK_EQ(result.headings[1].level, 2);
    CHECK(result.headings[1].source == HeadingSource::Tags);
    // Without the style sheet nothing is taken from the tags below the bookmarks.
    CHECK_EQ(detect_headings(lines, outline, transforms).tags_added, std::size_t{0});
}

TEST(styles_end_to_end_headings_by_colour_and_weight_producer_and_notes) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "styles_weight.pdf";
    options.output_dir = fresh_temp_dir("styles_weight");
    options.ocr = OcrMode::Off;
    const auto report = convert(options);
    REQUIRE(report.has_value());
    CHECK_EQ(report->sections, std::size_t{12});   // 4 bold chapters and 8 blue sections, nothing before the first
    const std::string notes = read_file(options.output_dir / "document.md");
    CHECK(notes.contains("* Styles of the text:"));
    CHECK(notes.contains("heading 1: Helvetica-Bold 10 pt, 4 lines"));
    CHECK(notes.contains("heading 2: Helvetica 10 pt #1A33B3, 8 lines"));
    CHECK(notes.contains("Made by: ReportLab test, read as other."));

    ConvertOptions latex;
    latex.input = fs::path(HTPD_TEST_DATA) / "latex_chapters.pdf";
    latex.output_dir = fresh_temp_dir("latex_chapters");
    latex.ocr = OcrMode::Off;
    REQUIRE(convert(latex).has_value());
    CHECK(read_file(latex.output_dir / "document.md").contains("read as LaTeX."));
    CHECK(fs::exists(latex.output_dir / "sections/0001-chapter-1-introduction.md"));

    ConvertOptions chrome;
    chrome.input = fs::path(HTPD_TEST_DATA) / "chrome_template.pdf";
    chrome.output_dir = fresh_temp_dir("chrome_template");
    chrome.ocr = OcrMode::Off;
    const auto chrome_report = convert(chrome);
    REQUIRE(chrome_report.has_value());
    CHECK_EQ(chrome_report->furniture.removed_lines, std::size_t{2});   // the date and title; the address with the count
    const std::string chrome_notes = read_file(chrome.output_dir / "document.md");
    CHECK(chrome_notes.contains("read as Chrome/Skia."));
    CHECK(chrome_notes.contains("10/24/26, 5:10 AM Charger status page"));
    CHECK(!read_file(chrome.output_dir / "sections/0001-charger-status.md").contains("example.org"));
}

TEST(errors_are_reported_not_thrown) {
    ConvertOptions options;
    options.input = fs::path(HTPD_TEST_DATA) / "does_not_exist.pdf";
    options.output_dir = fresh_temp_dir("e2e_error");
    const auto missing = convert(options);
    CHECK(!missing.has_value());
    CHECK(!fs::exists(options.output_dir));

    const fs::path not_pdf = fresh_temp_dir("not_pdf.txt");
    fs::create_directories(not_pdf.parent_path());
    std::ofstream(not_pdf) << "this is not a PDF";
    CHECK(!inspect(not_pdf).has_value());
}

}  // namespace

int main(int argc, char** argv) {
    const std::string_view filter = argc > 1 ? argv[1] : "";
    int ran = 0;
    for (const TestCase& test : registry()) {
        if (!filter.empty() && !std::string_view(test.name).contains(filter)) continue;
        const int before = g_failures;
        test.run();
        ++ran;
        std::printf("%s %s\n", g_failures == before ? "ok  " : "FAIL", test.name);
    }
    std::printf("%d tests, %d failed checks\n", ran, g_failures);
    return g_failures == 0 ? 0 : 1;
}
