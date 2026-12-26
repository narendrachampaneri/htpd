// The tests of `htpd ask` and of what it is built from. The harness is in harness.hpp, main() in test_main.cpp.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <random>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <unistd.h>   // getpid

#include "../src/net_kernels.hpp"
#include "../src/unicode_tables.hpp"
#include "harness.hpp"
#include "htpd/ask.hpp"
#include "htpd/bundle_reader.hpp"
#include "htpd/cache.hpp"
#include "htpd/converter.hpp"
#include "htpd/json.hpp"
#include "htpd/mcp.hpp"
#include "htpd/passages.hpp"
#include "htpd/search_network.hpp"
#include "htpd/sha256.hpp"
#include "htpd/unicode.hpp"
#include "htpd/word_pieces.hpp"
#include "htpd/word_search.hpp"

namespace fs = std::filesystem;
using namespace htpd;

namespace {

fs::path data_file(const char* name) { return fs::path(HTPD_TEST_DATA) / name; }

// A new empty folder for one test.
fs::path scratch(const std::string& name) {
    const fs::path dir = fs::temp_directory_path() / std::format("htpd-ask-test-{}", static_cast<long>(getpid())) / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

void write(const fs::path& file, std::string_view content) { std::ofstream(file, std::ios::binary) << content; }

// ---- characters (unicode.cpp) ---------------------------------------------

std::string small(std::string_view s) { return unicode::to_utf8(unicode::lower(unicode::from_utf8(s))); }
std::string plain(std::string_view s) { return unicode::to_utf8(unicode::nfkc(unicode::from_utf8(s))); }
std::string apart(std::string_view s) { return unicode::to_utf8(unicode::nfd(unicode::from_utf8(s))); }

TEST(unicode_every_character_is_what_python_says) {
    // The same sum as scripts/make_unicode.py makes over all characters: FNV-1a, 64 bits.
    std::uint64_t h = 0xCBF29CE484222325u;
    const auto add = [&h](std::uint64_t v) { h = (h ^ v) * 0x100000001B3u; };
    for (char32_t c = 0; c < 0x110000; ++c) {
        if (c >= 0xD800 && c < 0xE000) continue;
        const std::u32string_view one(&c, 1);
        add(static_cast<std::uint64_t>(unicode::is_word(c)) | static_cast<std::uint64_t>(unicode::is_space(c)) << 1 |
            static_cast<std::uint64_t>(unicode::is_mark(c)) << 2 | static_cast<std::uint64_t>(unicode::is_punctuation(c)) << 3 |
            static_cast<std::uint64_t>(unicode::is_control(c)) << 4);
        for (const char32_t x : unicode::lower(one)) add(x);
        for (const char32_t x : unicode::nfd(one)) add(x);
        for (const char32_t x : unicode::nfkc(one)) add(x);
    }
    CHECK_EQ(h, unicode::tables::kChecksum);
}

TEST(unicode_marks_and_letters_are_joined_and_taken_apart) {
    CHECK_EQ(plain("e\u0301"), "\u00E9");                                // é of two characters
    CHECK_EQ(plain("a\u0307\u0323"), "\u1EA1\u0307");                    // the dot below goes first
    CHECK_EQ(plain("\u1E9B\u0323"), "\u1E69");                           // ẛ and a dot below: ṩ
    CHECK_EQ(plain("\uFB01x\u00B2 \u2126 \uFF21"), "fix2 \u03A9 A");     // ligature, raised number, ohm sign, wide letter
    CHECK_EQ(plain("\u1112\u1161\u11AB\uAE00"), "\uD55C\uAE00");         // Korean letters make a syllable
    CHECK_EQ(plain("a\u0315\u0300\u05AE\u0300b"), "\u00E0\u05AE\u0300\u0315b");   // a line of Unicode's own test
    CHECK_EQ(apart("\u1EA1\u0307 \uD55C \uFB01"), "a\u0323\u0307 \u1112\u1161\u11AB \uFB01");
}

TEST(unicode_small_letters_know_the_end_of_a_greek_word) {
    CHECK_EQ(small("\u039F\u0394\u039F\u03A3"), "\u03BF\u03B4\u03BF\u03C2");         // ΟΔΟΣ -> οδος
    CHECK_EQ(small("\u03A3\u0391 \u03A3"), "\u03C3\u03B1 \u03C3");                   // no letter before it: σ
    CHECK_EQ(small("A\u03A3'B A\u03A3.' "), "a\u03C3'b a\u03C2.' ");                 // signs in between do not count
    CHECK_EQ(small("\u0130X"), "i\u0307x");
}

TEST(unicode_a_wrong_byte_is_found) {
    CHECK(unicode::is_utf8("caf\u00E9 \uFFFD \U0001F600"));   // the sign for "unknown" itself is a character
    for (const char* bad : {"\xFF", "a\xC3", "\xC0\x80", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xE2\x82"}) CHECK(!unicode::is_utf8(bad));
}

// ---- JSON (json.cpp) --------------------------------------------------------

TEST(json_values_are_read_and_written_as_they_stand) {
    const auto v = json::parse(R"( {"a":[1,-2.5e3,0.10,true,false,null],"b":{"c":"x\n\u00e9\ud83d\ude00\/"},"a2":"","b":7} )");
    REQUIRE(v.has_value());
    CHECK_EQ(json::write(*v), "{\"a\":[1,-2.5e3,0.10,true,false,null],\"b\":{\"c\":\"x\\n\u00E9\U0001F600/\"},\"a2\":\"\",\"b\":7}");
    CHECK_EQ(v->find("a")->items[1].number().value_or(0), -2500.0);
    CHECK_EQ(v->find("b")->integer().value_or(0), 7);              // a name that stands there twice: the last one
    CHECK(v->find("none") == nullptr && v->find("a")->find("a") == nullptr);
    CHECK(!v->find("a")->items[2].integer());                      // 0.10 is no whole number
    CHECK(!json::parse("1e999")->number());                        // larger than any number of the computer
    CHECK_EQ(json::quote("a\"\\\t\x01\x7F\xFF"), "\"a\\\"\\\\\\t\\u0001\\u007f\uFFFD\"");
}

TEST(json_broken_input_is_an_error_never_a_guess) {
    for (const char* bad : {"", " ", "{", "}", "[1,]", "[1 2]", "{\"a\"}", "{\"a\":}", "{\"a\":1,}", "{a:1}", "{'a':1}", "tru", "nul", "01", "-", "1.", ".5",
                            "1e", "+1", "0x10", "NaN", "\"", "\"\\", "\"\\x\"", "\"\\u12\"", "\"\\ud800\"", "\"\\ud800\\u0041\"", "\"\\udc00\"",
                            "\"a\nb\"", "\"\xFF\"", "1 2", "[1]]", "// 1", "\xEF\xBB\xBF" "1"}) {
        if (json::parse(bad).has_value()) std::fprintf(stderr, "read as JSON: %s\n", bad);
        CHECK(!json::parse(bad).has_value());
    }
    CHECK(json::parse(std::string(64, '[') + std::string(64, ']')).has_value());
    CHECK(!json::parse(std::string(65, '[') + std::string(65, ']')).has_value());
    CHECK(!json::parse(std::string(1'000'000, '[')).has_value());   // no stack is deep enough for this one
    CHECK(json::parse("[1").error().message.contains("byte 2"));
}

// ---- a converted document is read back (bundle_reader.cpp) ------------------

TEST(bundle_reader_reads_the_same_from_the_single_file_and_the_folder) {
    const fs::path examples = fs::path(HTPD_TEST_DATA).parent_path().parent_path() / "examples";
    const auto file = read_file_bytes(examples / "single-file/sample.htpd");
    REQUIRE(file.has_value());
    const auto one = read_single_file(*file, "x");
    const auto folder = read_bundle_folder(examples / "sample.htpd");
    REQUIRE(one.has_value() && folder.has_value());
    CHECK_EQ(one->title, "ACME DC Charger Controller Reference Manual");
    CHECK_EQ(one->source_file, "sample.pdf");
    CHECK_EQ(one->pages, 5);
    CHECK_EQ(one->sections.size(), std::size_t{14});
    CHECK_EQ(folder->title + folder->source_file, one->title + one->source_file);
    CHECK_EQ(folder->pages, one->pages);
    REQUIRE(folder->sections.size() == one->sections.size());
    for (std::size_t i = 0; i < one->sections.size(); ++i) {
        const BundleSection &a = one->sections[i], &b = folder->sections[i];
        CHECK_EQ(a.id + "|" + a.title + "|" + a.number, b.id + "|" + b.title + "|" + b.number);
        CHECK_EQ(a.parent, b.parent);
        CHECK_EQ(a.page_start * 10000 + a.page_end * 100 + a.span_page_end, b.page_start * 10000 + b.page_end * 100 + b.span_page_end);
        REQUIRE(a.blocks.size() == b.blocks.size());
        for (std::size_t k = 0; k < a.blocks.size(); ++k) {
            CHECK_EQ(a.blocks[k].text, b.blocks[k].text);
            CHECK(a.blocks[k].kind == b.blocks[k].kind && a.blocks[k].page == b.blocks[k].page);
        }
    }
    CHECK_EQ(one->sections[7].title, "2.1.1 Limits");
    CHECK_EQ(one->depth(7), std::size_t{2});
}

// A single file with these lines in its first section.
std::string single_file(std::string_view text, std::string_view more = "") {
    return std::format("---\nhtpd_file: \"0.1\"\ntitle: \"A \\\"b\\\" \\u00e9\"\nsource_file: \"m.pdf\"\npages: 9\n---\n\n# Sections\n\n"
                       "<!-- htpd section {{\"n\":1,\"id\":\"s1\",\"number\":\"1\",\"level\":1,\"pages\":[1,3,4],\"parent\":\"document\",\"ocr\":[2,3]}} -->\n"
                       "## [S1] 1 First\n\nPath: 1 First - pages 1-3\n\n{}\n{}\n[^source-pdf]: m.pdf\n", text, more);
}

TEST(bundle_reader_knows_what_is_text_and_what_is_structure) {
    const auto b = read_single_file(single_file("<!-- page 2 -->\n\n\\# no heading\n\n```text\nA | B | C\n<!-- page 3 -->\n# Text\n```\n\n````\n```\ncode\n````\n\n"
                                                "<!-- figure F3 -->\n![F3: A \\] b](#F3)\n\nPath: is text here\nand its second line\n\n<!-- htpd links -->\n* `x`\n"),
                                    "x.htpd");
    REQUIRE(b.has_value() && b->sections.size() == 1);
    CHECK_EQ(b->title, "A \"b\" \u00E9");
    const BundleSection& s = b->sections[0];
    CHECK_EQ(s.title + "|" + s.number + "|" + s.id, "1 First|1|s1");
    CHECK_EQ(s.ocr_pages.size(), std::size_t{2});
    REQUIRE(s.blocks.size() == 4);
    CHECK_EQ(s.blocks[0].text, "# no heading");   // the backslash is no text
    CHECK_EQ(s.blocks[1].text, "A | B | C\n<!-- page 3 -->\n# Text");   // inside a block nothing is structure
    CHECK(s.blocks[1].kind == BundleBlock::Kind::Table && s.blocks[2].kind == BundleBlock::Kind::Code);
    CHECK_EQ(s.blocks[2].text, "```\ncode");
    CHECK_EQ(s.blocks[3].text, "Path: is text here\nand its second line");   // the figure is none; the links are none
    CHECK_EQ(s.blocks[3].page, 2);
}

TEST(bundle_reader_a_section_is_never_above_itself) {
    const std::string more = "<!-- htpd section {\"id\":\"s2\",\"pages\":[1,1,1],\"parent\":\"s3\"} -->\n## [S2] Two\n\n"
                             "<!-- htpd section {\"id\":\"s3\",\"pages\":[1,1,1],\"parent\":\"s2\"} -->\n## [S3] Three\n\n"
                             "<!-- htpd section {\"id\":\"s4\",\"pages\":[1,\"x\"],\"parent\":\"s4\"} -->\n<!-- htpd section {broken} -->\n\ntext\n";
    const auto b = read_single_file(single_file("a", more), "x.htpd");
    REQUIRE(b.has_value() && b->sections.size() == 4);
    CHECK_EQ(b->sections[1].parent, 2);
    CHECK_EQ(b->sections[2].parent, -1);
    CHECK_EQ(b->sections[3].parent, -1);
    CHECK_EQ(b->depth(1), std::size_t{1});
    REQUIRE(b->sections[3].blocks.size() == 2);   // a wrong section line is text: nothing is lost
    CHECK_EQ(b->sections[3].blocks[1].text, "text");
}

TEST(bundle_reader_damaged_files_are_errors) {
    CHECK(!read_single_file("", "x").has_value());
    CHECK(!read_single_file("---\nhtpd_file: \"0.1\"\ntitle: \"no end\"\n", "x").has_value());
    CHECK(!read_single_file(single_file("\xFF"), "x").has_value());
    const auto open = read_single_file(single_file("<!-- page 99999999999999999999 -->\n\n```text\nno end"), "x");
    CHECK(open.has_value() && open->sections[0].blocks.size() == 1);
    CHECK(!read_bundle_folder(scratch("empty")).has_value());
}

// ---- passages (passages.cpp) ------------------------------------------------

// The passages of a document of one section, as "page:head>text" with " / " between two.
std::string pieces(std::vector<BundleBlock> blocks, std::size_t most = kPassageTokens) {
    Bundle b;
    b.sections.push_back({.id = "s1", .title = "1 One", .number = "1", .ocr_pages = {}, .blocks = std::move(blocks)});
    std::string out;
    for (const Passage& p : cut_passages(b, most)) {
        out += std::format("{}{}{}:{}{}{}", out.empty() ? "" : " / ", p.page, p.last_page != p.page ? std::format("-{}", p.last_page) : "", p.head,
                           p.head.empty() ? "" : ">", p.text);
    }
    return out;
}

TEST(passages_words_and_signs_are_counted_as_python_counts_them) {
    CHECK_EQ(count_tokens("The reset (ndmreset, bit 1) is 0x1f."), std::size_t{11});
    CHECK_EQ(count_tokens(""), std::size_t{0});
    CHECK_EQ(count_tokens("5\u00B0C \u2013 caf\u00E9\u00A0x\u00B2"), std::size_t{6});              // a non-breaking space is a space, ² is part of a word
    CHECK_EQ(count_tokens("\u0939\u093F\u0928\u094D\u0926\u0940"), std::size_t{6});                // the marks of हिन्दी are no letters
}

TEST(passages_a_paragraph_is_cut_between_sentences) {
    using enum BundleBlock::Kind;
    CHECK_EQ(pieces({{Paragraph, "One two. Three four! e.g. five? \u201CSix\u201D: (seven) 3.3 V. - eight", 4}}, 3),
             "4:One two. / 4:Three four! e.g. five? / 4:\u201CSix\u201D: / 4:(seven) 3.3 V. / 4:- eight");   // no cut before a small letter
    CHECK_EQ(pieces({{Paragraph, "One two. Three four! e.g. five?", 4}}, 7), "4:One two. / 4:Three four! e.g. five?");
    CHECK_EQ(pieces({{Paragraph, "One two. Three four!", 4}}, 6), "4:One two. Three four!");
    CHECK_EQ(pieces({{Paragraph, "One two three. Four five six. Seven.", 1}, {Paragraph, "Eight.", 2}, {Paragraph, "Nine.", 2}}, 6),
             "1:One two three. / 1:Four five six. Seven. / 2:Eight.\nNine.");
}

TEST(passages_short_paragraphs_stand_together_until_the_passage_is_full) {
    using enum BundleBlock::Kind;
    CHECK_EQ(pieces({{Paragraph, "A.  B", 1}, {Paragraph, "\u2022 C", 1}, {Paragraph, "D", 2}}), "1-2:A.  B\n\u2022 C\nD");   // the pages of its first and last line
    CHECK_EQ(pieces({{Paragraph, "One two.", 1}, {Paragraph, "Three four.", 1}, {Paragraph, "Five.", 1}}, 6), "1:One two.\nThree four. / 1:Five.");
    // What ends with ":" keeps what follows it, as long as it is short itself.
    CHECK_EQ(pieces({{Paragraph, "The steps are: ", 1}, {Paragraph, "one two three four five six seven", 1}}, 10), "1:The steps are: \none two three four five six seven");
    CHECK_EQ(pieces({{Paragraph, "The steps are;", 1}, {Paragraph, "one two three four five six seven", 1}}, 10), "1:The steps are; / 1:one two three four five six seven");
    CHECK_EQ(pieces({{Paragraph, "And the next steps are:", 1}, {Paragraph, "one two three four five", 1}}, 10), "1:And the next steps are: / 1:one two three four five");
    // A table and a listing stand alone.
    CHECK_EQ(pieces({{Paragraph, "One:", 1}, {Table, "N | V\na | 1", 1}, {Paragraph, "Two.", 1}, {Code, "int a;", 1}, {Paragraph, "Three.", 1}}),
             "1:One: / 1:N | V>a | 1 / 1:Two. / 1:int a; / 1:Three.");
    Bundle b = {};
    for (const char* title : {"A", "B"}) b.sections.push_back({.id = title, .title = title, .number = "", .ocr_pages = {}, .blocks = {{Paragraph, "x", 1}}});
    CHECK_EQ(cut_passages(b).size(), std::size_t{2});   // never two sections in one passage
}

TEST(passages_rows_have_the_first_row_as_their_head) {
    using enum BundleBlock::Kind;
    CHECK_EQ(pieces({{Table, "N | V\na | 1\nb | 2\nc | 3", 5}}, 6), "5:N | V>a | 1\nb | 2 / 5:N | V>c | 3");
    CHECK_EQ(pieces({{Table, "N | V", 5}}), "5:N | V>N | V");                       // one row is head and text
    CHECK_EQ(pieces({{Code, "int a;\nint b;", 5}}, 3), "5:int a; / 5:int b;");
    CHECK_EQ(pieces({{Table, "N | V\na | 1\n<!-- page 6 -->\nb | 2\nc | 3", 5}}, 12), "5-6:N | V>a | 1\n<!-- page 6 --> / 6:N | V>b | 2\nc | 3");
}

TEST(passages_of_a_pdf_are_those_of_the_converted_file) {
    for (const char* name : {"sample.pdf", "figures.pdf", "ruled_tables.pdf", "multipage_table.pdf", "tagged.pdf"}) {
        const fs::path dir = scratch("same");
        ConvertOptions options;
        options.input = data_file(name);
        options.output_dir = dir / "one.htpd";
        options.single_file = true;
        options.ocr = OcrMode::Off;
        REQUIRE(convert(options).has_value());
        OpenOptions open;
        open.ocr = OcrMode::Off;
        const auto a = open_document(options.input, open), b = open_document(options.output_dir, open);
        REQUIRE(a.has_value() && b.has_value());
        const Search x(*a), y(*b);
        REQUIRE(!x.passages().empty() && x.passages().size() == y.passages().size());
        for (std::size_t i = 0; i < x.passages().size(); ++i) {
            CHECK_EQ(passage_for_network(x.bundle(), x.passages()[i]), passage_for_network(y.bundle(), y.passages()[i]));
            CHECK_EQ(x.passages()[i].page, y.passages()[i].page);
        }
    }
}

// ---- word search (word_search.cpp) ------------------------------------------

std::string stems(std::string_view s) {
    std::string out;
    for (const std::string& w : search_stems(s)) out += (out.empty() ? "" : " ") + w;
    return out;
}

TEST(word_search_words_are_compared_by_their_stems) {
    CHECK_EQ(stems("What is the Board saving, saved or saves?"), "board sav sav sav");
    CHECK_EQ(stems("is using I\u00B2C at 25\u00B0C, red ings"), "using i2c 25 c red ing");   // three letters must stay
    CHECK_EQ(stems("L\u00C4NGE caf\u00E9s"), "l\u00E4ng caf\u00E9");
}

Bundle bundle_of(std::initializer_list<std::pair<const char*, std::vector<BundleBlock>>> sections) {
    Bundle b;
    b.source_file = "m.pdf";
    b.pages = 9;
    for (const auto& [title, blocks] : sections) b.sections.push_back({.id = title, .title = title, .number = "", .ocr_pages = {}, .blocks = blocks});
    return b;
}

TEST(word_search_rare_words_count_more_and_titles_count_too) {
    using enum BundleBlock::Kind;
    const Bundle b = bundle_of({{"Reset", {{Paragraph, "The board starts.", 1}}},
                                {"Power", {{Paragraph, "The board is on.", 2}, {Table, "Board | Volt\nmain | 5", 3}, {Paragraph, "Nothing.", 3}}}});
    const std::vector<Passage> passages = cut_passages(b);
    const WordSearch search(b, passages, 2);
    const auto order = [&](std::string_view q, std::size_t most) {
        std::string out;
        for (const Hit& h : search.best(q, most)) out += std::format("{} ", h.passage);
        return out;
    };
    CHECK_EQ(order("resets the board", 9), "0 1 2 ");   // "reset" stands in one title only
    CHECK_EQ(order("board volts", 9), "2 1 0 ");           // the head of a table is searched; the shorter passage first
    CHECK_EQ(order("board volts", 1), "2 ");
    CHECK_EQ(order("what is it?", 9), "");
    CHECK(std::abs(search.best("reset", 1)[0].score - 1.20397f) < 1e-4f);         // the numbers of the reference in Python
    CHECK(std::abs(search.best("board volts", 1)[0].score - 1.28113f) < 1e-4f);
}

// ---- the search network (word_pieces.cpp, search_network.cpp) ---------------

// tests/data/small_network.bin: random numbers, two judges (widths 8 and 20), made by make_small_network.py.
const std::string& network_bytes() {
    static const std::string bytes = read_file_bytes(data_file("small_network.bin")).value_or("");
    return bytes;
}

// The same file with another text in its head (JSON).
std::string changed_network(std::string_view from, std::string_view to) {
    const std::string& b = network_bytes();
    std::uint32_t size = 0;
    std::memcpy(&size, b.data() + 8, 4);
    std::string head = b.substr(12, size);
    const std::size_t at = head.find(from);
    if (at == std::string::npos) return {};
    head.replace(at, from.size(), to);
    size = static_cast<std::uint32_t>(head.size());
    std::string out = b.substr(0, 8) + std::string(reinterpret_cast<const char*>(&size), 4) + head;
    out.resize((out.size() + 63) / 64 * 64, '\0');
    return out + b.substr((12 + b.find("\0", 12, 1) - 12 + 63) / 64 * 64);
}

TEST(word_pieces_are_cut_as_bert_cuts_them) {
    const std::string list = "[PAD]\n[UNK]\n[CLS]\n[SEP]\ndm\n##con\n##tro\n##l\nreset\n.\n_\ncafe\n$\n\xE4\xB8\xAD\n##\nr\n##eset\nreset";
    const auto pieces = WordPieces::read(list);
    REQUIRE(pieces.has_value());
    const auto cut = [&](std::string_view text) {
        std::string out;
        for (const int i : pieces->cut(text)) out += std::format("{} ", i);
        return out;
    };
    CHECK_EQ(cut("dmcontrol"), "4 5 6 7 ");
    CHECK_EQ(cut("DMcontrol._ RESET"), "4 5 6 7 9 10 17 ");   // the longest piece first; one that is there twice is the last
    CHECK_EQ(cut("dmcontrox reset"), "1 17 ");                // no rest may stay: the whole word is unknown
    CHECK_EQ(cut("Caf\u00E9 cafe\u0301 $\u4E2D\u4E2D."), "11 11 12 13 13 9 ");
    CHECK_EQ(cut("re\x01set re\u00ADset r\u200Beset"), "1 1 1 1 15 1 ");   // characters that are not seen end a word
    CHECK_EQ(cut(std::string("res\0et", 6)), "17 ");          // but a NUL is left out
    CHECK_EQ(cut("dm" + std::string("con", 3)), "4 5 ");
    std::string word = "dm";
    while (word.size() < 98) word += "con";
    CHECK(cut(word).starts_with("4 5 5 "));
    CHECK_EQ(cut(word + "con"), "1 ");                        // more than 100 characters
    CHECK_EQ(pieces->cut("dmcontrol", 2).size(), std::size_t{2});
    CHECK(!WordPieces::read("a\nb").has_value());
}

TEST(network_scores_are_those_of_the_reference_on_every_kind_of_processor) {
    auto n = SearchNetwork::read(network_bytes());
    REQUIRE(n.has_value());
    CHECK_EQ(n->judges(), std::size_t{2});
    CHECK_EQ(n->keep(0) * 10 + n->keep(1), std::size_t{20});
    CHECK(n->unsure_below() == -3.5f && n->gap() == 2.5f);
    std::string many;
    for (int i = 0; i < 30; ++i) many += "power ";
    // Computed by tests/data/make_small_network.py. The second question and a passage are longer than the judges read.
    const std::vector<std::vector<std::string>> texts = {{"how hot may it get?", "temperature | 85 \u00B0 c", "the board is work", "", "reset the volt"},
                                                         {"a very long question that goes on and on", many, "the board is work", "the board is work"}};
    const std::vector<std::vector<std::vector<double>>> want = {{{6.80113, 7.70876, 6.65199, 7.92167}, {6.95228, 7.60102, 8.23186, 8.12752}},
                                                                {{7.90469, 8.29314, 8.29314}, {7.69013, 7.64018, 7.64018}}};
    REQUIRE(!net::kernels().empty() && net::kernels().back()->name == "plain");
    for (const net::Kernels* k : net::kernels()) {
        REQUIRE(n->use_kernels(k->name));
        const double most = k->whole_product != nullptr ? 2e-3 : 1e-4;   // whole numbers of 16 bits are a little less exact
        for (std::size_t q = 0; q < texts.size(); ++q) {
            std::vector<std::vector<int>> pieces;
            for (const std::string& t : texts[q]) pieces.push_back(n->pieces(t));
            const std::vector<std::span<const int>> passages(pieces.begin() + 1, pieces.end());
            for (std::size_t judge = 0; judge < 2; ++judge) {
                for (const unsigned threads : {1u, 3u}) {
                    const std::vector<float> got = n->scores(judge, pieces[0], passages, threads);
                    REQUIRE(got.size() == want[q][judge].size());
                    for (std::size_t i = 0; i < got.size(); ++i) {
                        if (std::abs(got[i] - want[q][judge][i]) > most) std::fprintf(stderr, "    %s: %f, not %f\n", std::string(k->name).c_str(), got[i], want[q][judge][i]);
                        CHECK(std::abs(got[i] - want[q][judge][i]) <= most);
                    }
                }
            }
        }
        const std::vector<float> a = n->meaning(n->pieces("hot boards?")), b = n->meaning(n->pieces("reset the volt"));
        const std::vector<double> about = {-0.12624, 0.04413, -0.3797, 0.42662, 0.80744, -0.06302};
        REQUIRE(a.size() == about.size());
        for (std::size_t i = 0; i < a.size(); ++i) CHECK(std::abs(a[i] - about[i]) < 1e-5);
        CHECK(std::abs(n->likeness(a, b) + 0.56183f) < 1e-5f);
        CHECK_EQ(n->likeness(a, n->meaning(n->pieces("a xyz\u00FE"))), 0.0f);   // no piece that the finder knows
    }
    CHECK(!n->use_kernels("none"));
    CHECK(n->scores(0, n->pieces("a"), {}, 2).empty());
}

TEST(network_a_damaged_file_is_an_error) {
    const std::string& good = network_bytes();
    REQUIRE(SearchNetwork::read(changed_network("\"format\":1", "\"format\":1")).has_value());   // the helper changes nothing else
    const auto wrong = [](std::string_view from, std::string_view to, std::string_view message) {
        const std::string bytes = changed_network(from, to);
        REQUIRE(!bytes.empty());
        const auto n = SearchNetwork::read(bytes);
        if (n.has_value() || !n.error().message.contains(message)) std::fprintf(stderr, "    %s: %s\n", std::string(to).c_str(), n ? "was read" : n.error().message.c_str());
        CHECK(!n.has_value() && n.error().message.contains(message));
    };
    wrong("\"format\":1", "\"format\":2", "does not know");
    wrong("\"format\":1", "\"format\":", "not JSON");
    wrong("\"judges\":[", "\"judges\":[{},{},{},", "one to four judges");
    wrong("\"judges\"", "\"none\"", "one to four judges");
    wrong("\"layers\":3", "\"layers\":4", "'judge2.3.q' is missing");
    wrong("\"layers\":3", "\"layers\":4e18", "wrong sizes");
    wrong("\"width\":20", "\"width\":24", "'judge2.words' has a wrong size");
    wrong("\"heads\":4", "\"heads\":3", "wrong sizes");
    wrong("\"heads\":4", "\"heads\":0", "wrong sizes");
    wrong("\"inner\":37", "\"inner\":-37", "wrong sizes");
    wrong("\"keep\":2", "\"keep\":\"2\"", "wrong sizes");
    wrong("\"places\":24", "\"places\":25", "has a wrong size");
    wrong("\"places\":24", "\"places\":16", "for its texts");
    wrong("\"q_max\":6", "\"q_max\":17", "for its texts");
    wrong("\"finder\":{\"width\":6}", "\"finder\":{}", "no finder");
    wrong("judge.vocab", "judge.xocab", "'judge.vocab' is missing");
    wrong("\"i8\",\"shape\":[", "\"i9\",\"shape\":[", "not inside the file");
    wrong("\"i8\",\"shape\":[", "\"i8\",\"shape\":[4294967296,4294967296,", "not inside the file");
    wrong("\"i8\",\"shape\":[", "\"i8\",\"shape\":[0,", "not inside the file");
    wrong("\"at\":0", "\"at\":1e15", "not described well");
    wrong("\"at\":0", "\"at\":-1", "not described well");
    for (const std::string& bytes : {std::string(), std::string("HTPDNN1\n"), std::string(100, 'x'), std::string("HTPDNN1\n\xFF\xFF\xFF\xFF{}"), good.substr(0, 500),
                                     good.substr(0, good.size() - 1), good.substr(0, good.size() / 2)}) {
        CHECK(!SearchNetwork::read(bytes).has_value());
    }
    CHECK(SearchNetwork::open("/does/not/exist").error().message.contains("cannot read"));
}

TEST(network_no_byte_of_a_file_can_crash_it) {
    std::mt19937 random(11);
    const std::string& good = network_bytes();
    std::uint32_t head = 0;
    std::memcpy(&head, good.data() + 8, 4);
    int read = 0;
    for (int round = 0; round < 1500; ++round) {
        std::string bytes = good;
        for (int k = 0; k < 3; ++k) {   // digits of the head mostly: the sizes; then any byte
            const std::size_t at = round % 3 == 0 ? random() % bytes.size() : 8 + random() % head;
            bytes[at] = round % 3 == 1 ? static_cast<char>('0' + random() % 10) : static_cast<char>(random() % 256);
        }
        const auto n = SearchNetwork::read(bytes);
        if (!n) continue;
        ++read;
        const std::vector<int> pieces = n->pieces("how hot may the board get? 85 \u00B0c");
        const std::vector<std::span<const int>> passages(2, pieces);
        for (std::size_t j = 0; j < n->judges(); ++j) CHECK(std::isfinite(n->scores(j, pieces, passages, 1)[1]));
        CHECK(std::isfinite(n->likeness(n->meaning(pieces), n->meaning(pieces))));
    }
    CHECK(read > 100);
}

// ---- the choice and the answer (ask.cpp) ------------------------------------

std::string chosen(const Bundle& b, std::initializer_list<Ranked> ranked, std::size_t tokens, float gap) {
    Answer a{"q", choose(b, cut_passages(b, 4), std::vector<Ranked>(ranked), tokens, gap), false};
    std::string out = answers_as_text(b, std::span(&a, 1));
    return out.substr(out.find("\n\n") + 2);
}

TEST(answer_neighbours_are_one_part_and_the_best_part_comes_first) {
    using enum BundleBlock::Kind;
    const Bundle b = bundle_of({{"1 A", {{Paragraph, "One two. Three four. Five six.", 1}, {Paragraph, "Seven.", 2}}}, {"2 B", {{Paragraph, "Eight.", 2}}}});
    // Passages: 0 "One two." 1 "Three four." 2 "Five six." 3 "Seven." 4 "Eight."
    CHECK_EQ(chosen(b, {{1, 5}, {0, 4}, {3, 3}}, 700, 9), "[p 1 | 1 A]\nOne two. Three four.\n\n[p 2 | 1 A]\nSeven.\n");
    CHECK_EQ(chosen(b, {{4, 5}, {2, 4}, {3, 3}}, 700, 9), "[p 2 | 2 B]\nEight.\n\n[p 1-2 | 1 A]\nFive six.\nSeven.\n");   // another section is another part
}

TEST(answer_a_cut_paragraph_is_whole_again_and_nothing_stands_there_twice) {
    using enum BundleBlock::Kind;
    const Bundle b = bundle_of({{"A", {{Paragraph, "One two. Three four. Five six.", 1}, {Paragraph, "- Seven.", 2}, {Table, "N | V\na | 1", 2}, {Paragraph, "Eight.", 2}}}});
    const std::vector<Passage> passages = cut_passages(b, 7);
    REQUIRE(passages.size() == 4);   // "One two. Three four." and "Five six.\n- Seven.", the table, "Eight."
    const auto text = [&](std::vector<Ranked> ranked) {
        std::string out;
        for (const AnswerPart& p : choose(b, passages, ranked, 700, 9)) out += part_as_text(p);
        return out;
    };
    CHECK_EQ(text({{1, 5}, {0, 4}}), "[p 1-2 | A]\nOne two. Three four. Five six.\n- Seven.\n");
    CHECK_EQ(text({{1, 5}, {3, 4}, {2, 3}, {0, 2}}), "[p 1-2 | A]\nOne two. Three four. Five six.\n- Seven.\nN | V\na | 1\nEight.\n");
    CHECK_EQ(text({{1, 5}, {3, 4}}), "[p 1-2 | A]\nFive six.\n- Seven.\n[p 2 | A]\nEight.\n");
}

TEST(answer_ends_at_the_budget_and_far_below_the_best_score) {
    using enum BundleBlock::Kind;
    const Bundle b = bundle_of({{"A", {{Paragraph, "One two three four five. Six. Seven eight nine ten eleven. Twelve.", 1}}}});
    CHECK_EQ(chosen(b, {{0, 5}, {2, 4}}, 1, 9), "[p 1 | A]\nOne two three four five.\n");             // the best one is always there
    CHECK_EQ(chosen(b, {{0, 5}, {2, 4}, {1, 3}}, 14, 9), "[p 1 | A]\nOne two three four five. Six.\n");   // the second is too long, the third is not
    CHECK_EQ(chosen(b, {{0, 5}, {1, 3.1f}, {3, 2.9f}}, 700, 2), "[p 1 | A]\nOne two three four five. Six.\n");
    CHECK_EQ(chosen(b, {{0, 5}, {1, 5, false}}, 700, 9), "[p 1 | A]\nOne two three four five.\n");    // its score is of another kind
    CHECK_EQ(chosen(b, {}, 700, 9), "No passage matches the words of the question.\n");
}

TEST(answer_a_piece_of_a_table_keeps_its_head_row) {
    using enum BundleBlock::Kind;
    const Bundle b = bundle_of({{"A", {{Table, "N | V\na | 1\nb | 2\nc | 3\nd | 4", 1}, {Code, "x | y\nint b;\nint c;", 2}}}});
    CHECK_EQ(chosen(b, {{1, 5}, {2, 4}}, 700, 9), "[p 1 | A]\nN | V\nb | 2\nc | 3\n");
    CHECK_EQ(chosen(b, {{4, 5}}, 700, 9), "[p 2 | A]\nx | y\nint b;\n");   // the first line of a listing is text, no head
    CHECK_EQ(chosen(b, {{5, 5}}, 700, 9), "[p 2 | A]\nint c;\n");
}

TEST(answer_pages_ocr_and_marks_inside_a_table) {
    using enum BundleBlock::Kind;
    Bundle b = bundle_of({{"A\x1B[31m]\n b", {{Table, "N | V\n<!-- page 8 -->\na | 1\x07", 7}}}});
    b.sections[0].ocr_pages = {8};
    Answer a{"q", choose(b, cut_passages(b), std::vector<Ranked>{{0, 1.5f}}, 700, 1), true};
    CHECK_EQ(answers_as_text(b, std::span(&a, 1)), "m.pdf, 9 pages\n\nThe document may not answer this. The closest passages:\n[p 7-8, OCR | A[31m]  b]\nN | V\na | 1\n");
    CHECK_EQ(answers_as_json(b, std::span(&a, 1)), "{\"file\":\"m.pdf\",\"pages\":9,\"answers\":[{\"question\":\"q\",\"unsure\":true,\"passages\":[{\"pages\":[7,8],"
             "\"ocr\":true,\"section\":\"A[31m]  b\",\"score\":1.5000,\"text\":\"N | V\\na | 1\"}]}]}\n");
}

TEST(search_the_judges_work_one_after_the_other) {
    using enum BundleBlock::Kind;
    const auto n = SearchNetwork::read(network_bytes());
    REQUIRE(n.has_value());
    const Bundle b = bundle_of({{"a", {{Paragraph, "power is it", 1}}}, {"b", {{Paragraph, "the board is hot", 1}}}, {"c", {{Paragraph, "temperature 85", 1}}},
                                {"d", {{Paragraph, "get the volt", 1}}}, {"e", {{Paragraph, "may the board work", 1}}}});
    const Search search(b, &*n, 2);
    AskSettings settings;
    const std::vector<Ranked> ranked = search.rank("how hot is the board?", settings);
    REQUIRE(ranked.size() == 5);   // two have a word of the question, the finder gives all
    const std::vector<int> question = n->pieces("how hot is the board?");
    const auto score = [&](std::size_t judge, std::size_t passage) {
        const std::vector<int> pieces = n->pieces(passage_for_network(b, search.passages()[passage]));
        const std::span<const int> one(pieces);
        return n->scores(judge, question, std::span(&one, 1), 1)[0];
    };
    float worst_kept = 0;
    for (std::size_t i = 0; i < ranked.size(); ++i) {
        const bool kept = i < 2;   // judge1 hands on two
        CHECK_EQ(ranked[i].judged, kept);
        CHECK(std::abs(ranked[i].score - score(kept ? 1 : 0, ranked[i].passage)) < 1e-4f);
        if (i != 0 && i != 2) CHECK(ranked[i].score <= ranked[i - 1].score);
        if (kept) worst_kept = std::min(i == 0 ? 1e9f : worst_kept, score(0, ranked[i].passage));
        else CHECK(score(0, ranked[i].passage) <= worst_kept);
    }
    settings.by_words = 1;
    settings.by_meaning = 0;
    CHECK_EQ(search.rank("how hot is the board?", settings).size(), std::size_t{1});
    settings.by_words = 0;
    settings.by_meaning = 3;
    CHECK_EQ(search.rank("how hot is the board?", settings).size(), std::size_t{3});
    CHECK_EQ(Search(b).rank("how hot is the board?", AskSettings{}).size(), std::size_t{2});   // no network: the word search alone
}

TEST(search_makes_one_list_of_the_words_and_the_meaning) {
    const auto order = [](std::vector<std::size_t> words, std::vector<std::size_t> meaning) {
        std::string out;
        for (const Ranked& r : fused(words, meaning)) out += std::format("{}{} ", r.passage, r.judged ? "!" : "");
        return out;
    };
    CHECK_EQ(order({5, 3, 9}, {9, 7, 5}), "5 9 3 7 ");   // 5 and 9 stand in both lists; with equal sums the words go first
    CHECK_EQ(order({1, 2, 3, 4}, {4, 6}), "4 1 2 6 3 ");
    CHECK_EQ(order({}, {4, 6}), "4 6 ");
    CHECK_EQ(order({8, 2}, {}), "8 2 ");
    CHECK_EQ(order({}, {}), "");
    const std::vector<std::size_t> a = {5, 3}, b = {7, 5};
    CHECK_EQ(fused(a, b)[0].score, static_cast<float>(1.0 / 30 + 1.0 / 31));
}

TEST(search_the_neighbours_of_a_good_candidate_are_candidates_too) {
    using enum BundleBlock::Kind;
    const Bundle b = bundle_of({{"1 A", {{Paragraph, "One two. Three four. Five six. Seven eight.", 1}}}, {"2 B", {{Paragraph, "Nine.", 2}}}});
    const std::vector<Passage> passages = cut_passages(b, 4);
    REQUIRE(passages.size() == 5);   // four of section A and one of section B
    const auto order = [&](std::vector<Ranked> ranked) {
        std::string out;
        for (const Ranked& r : with_neighbours(ranked, passages)) out += std::format("{}:{:.1f}{} ", r.passage, r.score, r.judged ? "!" : "");
        return out;
    };
    CHECK_EQ(order({{1, 10, false}, {4, 8, false}}), "1:10.0 4:8.0 0:3.0 2:3.0 ");           // 3 stands in another section than 4
    CHECK_EQ(order({{4, 8, false}, {1, 7, false}, {2, 6, false}}), "4:8.0 1:7.0 2:6.3 0:2.1 3:1.8 ");   // each once; 3 is beside 2 as it was
    CHECK_EQ(order({{2, 5, false}, {4, 5, false}, {0, 5, false}}), "2:5.0 4:5.0 0:5.0 1:1.5 3:1.5 ");   // alike: as they came
    CHECK_EQ(order({}), "");

    // The search uses it: one passage has the word, and the one beside it is ranked too.
    std::string text = "The board.", other = "It.";
    for (int i = 0; i < 40; ++i) (text += " it") += i < 39 ? "" : ".", (other += " is") += i < 39 ? "" : ".";
    const auto n = SearchNetwork::read(network_bytes());
    REQUIRE(n.has_value());
    const Search search(bundle_of({{"a", {{Paragraph, text, 1}, {Paragraph, other, 1}}}}), &*n, 1);
    REQUIRE(search.passages().size() == 2);
    AskSettings settings;
    settings.by_meaning = 0;
    CHECK_EQ(search.rank("the board", settings).size(), std::size_t{2});
}

TEST(search_the_first_judge_reads_only_the_best_candidates) {
    using enum BundleBlock::Kind;
    const std::string bytes = changed_network("\"gap\":2.5", "\"gap\":2.5,\"read\":3");
    const auto n = SearchNetwork::read(bytes);
    REQUIRE(n.has_value());
    CHECK_EQ(n->candidates(), std::size_t{3});
    CHECK_EQ(SearchNetwork::read(network_bytes())->candidates(), std::size_t{0});
    const Bundle b = bundle_of({{"a", {{Paragraph, "power is it", 1}}}, {"b", {{Paragraph, "the board is hot", 1}}}, {"c", {{Paragraph, "temperature 85", 1}}},
                                {"d", {{Paragraph, "get the volt", 1}}}, {"e", {{Paragraph, "may the board work", 1}}}});
    const Search search(b, &*n, 2);
    const std::string question = "how hot is the board?";
    // The two lists, made here from their parts.
    std::vector<std::size_t> words, meaning = {0, 1, 2, 3, 4};
    for (const Ranked& r : Search(b).rank(question, {})) words.push_back(r.passage);
    const auto close = [&](std::size_t i) { return n->likeness(n->meaning(n->pieces(question)), n->meaning(n->pieces(passage_for_network(b, search.passages()[i])))); };
    std::ranges::stable_sort(meaning, std::greater{}, close);
    const std::vector<Ranked> before = fused(words, meaning);
    const auto passages = [](std::span<const Ranked> ranked) {
        std::set<std::size_t> out;
        for (const Ranked& r : ranked) out.insert(r.passage);
        return out;
    };
    const std::vector<Ranked> ranked = search.rank(question, {});
    REQUIRE(ranked.size() == 5 && before.size() == 5);
    CHECK(passages(std::span(ranked).first(3)) == passages(std::span(before).first(3)));
    CHECK(ranked[0].judged && ranked[1].judged && !ranked[2].judged);   // judge1 read three and handed on two
    for (const std::size_t i : {3u, 4u}) {                              // no judge read these
        CHECK_EQ(ranked[i].passage, before[i].passage);
        CHECK_EQ(ranked[i].score, before[i].score);
        CHECK(!ranked[i].judged);
    }
    AskSettings settings;
    settings.read = 1;   // the setting goes before the file
    const std::vector<Ranked> one = search.rank(question, settings);
    CHECK(one[0].passage == before[0].passage && one[0].judged && !one[1].judged && one[1].score == before[1].score);
    settings.read = 0;   // all
    CHECK(std::ranges::none_of(search.rank(question, settings), [&](const Ranked& r) { return r.score == before[4].score; }));
}

TEST(search_the_file_of_the_network_says_what_is_unsure_and_far_below) {
    using enum BundleBlock::Kind;
    const Bundle b = bundle_of({{"a", {{Paragraph, "power is it", 1}}}, {"b", {{Paragraph, "the board is hot", 1}}}});
    const auto parts = [&](const char* unsure, const char* gap) {
        const std::string bytes = changed_network("\"unsure_below\":-3.5,\"gap\":2.5", std::format("\"unsure_below\":{},\"gap\":{}", unsure, gap));
        const auto n = SearchNetwork::read(bytes);
        const Answer a = Search(b, &*n, 1).ask("how hot is the board?", {});
        return std::format("{}{}", a.parts.size(), a.unsure ? " unsure" : "");
    };
    CHECK_EQ(parts("-50", "1000"), "2");
    CHECK_EQ(parts("50", "0"), "1 unsure");
    CHECK_EQ(parts("null", "1000"), "2");
}

// ---- the cache (cache.cpp) --------------------------------------------------

TEST(sha256_is_the_same_with_and_without_the_instructions_for_it) {
    std::string bytes;
    for (int i = 0; i < 700; ++i) bytes += static_cast<char>(i * 7 + i / 13);
    const auto sum = [&](std::size_t size, std::size_t step, bool plain) {
        Sha256 hash(plain);
        for (std::size_t at = 0; at < size; at += step) {
            const std::string_view part = std::string_view(bytes).substr(at, std::min(step, size - at));
            hash.update({reinterpret_cast<const std::uint8_t*>(part.data()), part.size()});
        }
        return to_hex(hash.finish());
    };
    for (std::size_t size = 0; size <= bytes.size(); size += 9) {
        CHECK_EQ(sum(size, 1000, false), sum(size, 1000, true));
        CHECK_EQ(sum(size, 61, false), sum(size, 1000, true));
    }
}

TEST(cache_gives_back_what_was_kept_and_nothing_damaged) {
    const fs::path folder = scratch("cache") / "a" / "htpd";
    const TextCache cache(folder);
    const std::string key = std::string(64, 'a') + "-deu";
    CHECK(!cache.find(key));
    cache.store(key, {"the text\nof a file", true});
    const auto kept = cache.find(key);
    REQUIRE(kept.has_value());
    CHECK_EQ(kept->text, "the text\nof a file");
    CHECK(kept->pictures_unread);
    CHECK(!cache.find(std::string(64, 'a')));   // another language, another text
    CHECK_EQ(cache.file(key).filename().string(), std::string(64, 'a') + "-" + kVersion + ".2-deu.text");
    CHECK(fs::status(folder).permissions() == fs::perms::owner_all);
    CHECK(fs::status(cache.file(key)).permissions() == (fs::perms::owner_read | fs::perms::owner_write));
    CHECK_EQ(std::distance(fs::directory_iterator(folder), fs::directory_iterator()), 1);   // no unfinished file stays

    const std::string good = read_file_bytes(cache.file(key)).value_or("");
    for (std::size_t at = 0; at < good.size(); ++at) {   // any byte
        std::string bad = good;
        bad[at] = static_cast<char>(bad[at] ^ 1);
        write(cache.file(key), bad);
        CHECK(!cache.find(key));
    }
    for (const std::string& bad : {std::string(), good.substr(0, good.size() - 1), good + "x", std::string("\n")}) {
        write(cache.file(key), bad);
        CHECK(!cache.find(key));
    }
    cache.store(key, {"again", false});
    CHECK(cache.find(key) && !cache.find(key)->pictures_unread);
}

TEST(cache_the_files_not_used_for_longest_go_first) {
    const fs::path folder = scratch("room");
    const TextCache cache(folder, 1000);
    const auto key = [](char c) { return std::string(64, c); };
    const auto age = [&](const fs::path& file, int hours) { fs::last_write_time(file, fs::file_time_type::clock::now() - std::chrono::hours(hours)); };
    write(folder / "other.text", std::string(5000, 'x'));   // not a file of the cache: it does not count and is never removed
    write(folder / (key('0') + "-x.text-1-1.part"), "x");
    age(folder / (key('0') + "-x.text-1-1.part"), 30);
    for (const char c : {'a', 'b', 'c'}) cache.store(key(c), {std::string(250, c), false});
    age(cache.file(key('a')), 3);
    age(cache.file(key('b')), 2);
    age(cache.file(key('c')), 1);
    CHECK(cache.find(key('a')).has_value());   // now it is the last one that was used
    cache.store(key('d'), {std::string(250, 'd'), false});
    CHECK(cache.find(key('a')) && !cache.find(key('b')) && cache.find(key('c')) && cache.find(key('d')));
    cache.store(key('e'), {std::string(2000, 'e'), false});   // larger than the whole cache may be
    CHECK(!cache.find(key('e')) && cache.find(key('d')));
    CHECK(fs::exists(folder / "other.text") && !fs::exists(folder / (key('0') + "-x.text-1-1.part")));
}

TEST(cache_where_it_is) {
    const std::string home = std::getenv("HOME") != nullptr ? std::getenv("HOME") : "", xdg = std::getenv("XDG_CACHE_HOME") != nullptr ? std::getenv("XDG_CACHE_HOME") : "";
    setenv("HOME", "/home/x", 1);
    setenv("XDG_CACHE_HOME", "/c", 1);
    CHECK_EQ(TextCache::usual_folder().string(), "/c/htpd");
    setenv("XDG_CACHE_HOME", "not/absolute", 1);
    CHECK_EQ(TextCache::usual_folder().string(), "/home/x/.cache/htpd");
    unsetenv("XDG_CACHE_HOME");
    unsetenv("HOME");
    CHECK(TextCache::usual_folder().empty());
    if (!home.empty()) setenv("HOME", home.c_str(), 1);
    if (!xdg.empty()) setenv("XDG_CACHE_HOME", xdg.c_str(), 1);
}

TEST(cache_a_pdf_is_converted_once) {
    const fs::path dir = scratch("once");
    fs::copy_file(data_file("sample.pdf"), dir / "first.pdf");
    int converted = 0;
    OpenOptions options;
    options.ocr = OcrMode::Off;
    options.cache = dir / "cache";
    options.on_progress = [&](int done, int) { converted += done == 1; };
    const auto one = open_document(dir / "first.pdf", options);
    REQUIRE(one.has_value());
    CHECK_EQ(converted, 1);
    fs::rename(dir / "first.pdf", dir / "second.pdf");
    const auto two = open_document(dir / "second.pdf", options);
    REQUIRE(two.has_value());
    CHECK_EQ(converted, 1);
    CHECK_EQ(two->source_file, "second.pdf");   // the same document under its name of today
    CHECK_EQ(cut_passages(*two).size(), cut_passages(*one).size());
    std::ofstream(dir / "second.pdf", std::ios::app) << "\n";   // another file
    CHECK(open_document(dir / "second.pdf", options).has_value());
    CHECK_EQ(converted, 2);
    options.password = "secret";   // the text of a protected PDF is not kept
    CHECK(open_document(dir / "second.pdf", options).has_value());
    CHECK_EQ(converted, 3);
    options.password.clear();
    options.cache.clear();
    CHECK(open_document(dir / "second.pdf", options).has_value());
    CHECK_EQ(converted, 4);
    CHECK_EQ(std::distance(fs::directory_iterator(dir / "cache"), fs::directory_iterator()), 2);
}

TEST(cache_pictures_that_could_not_be_read_are_tried_again) {
    const fs::path dir = scratch("pictures");
    write(dir / "tesseract", "#!/bin/sh\necho 'tesseract 1.0'\n[ \"$1\" = --list-langs ] && echo eng\nexit 0\n");   // reads nothing, but is there
    fs::permissions(dir / "tesseract", fs::perms::owner_all);
    int converted = 0;
    OpenOptions options;
    options.cache = dir / "cache";
    options.ocr_options.program = "/no/such/program";
    options.on_progress = [&](int done, int) { converted += done == 1; };
    (void)open_document(data_file("ocr.pdf"), options);
    (void)open_document(data_file("ocr.pdf"), options);
    CHECK_EQ(converted, 1);
    options.ocr_options.program = (dir / "tesseract").string();
    (void)open_document(data_file("ocr.pdf"), options);
    CHECK_EQ(converted, 2);
    (void)open_document(data_file("ocr.pdf"), options);
    CHECK_EQ(converted, 2);
}

// ---- the command `htpd ask` (ask_command.cpp) -------------------------------

struct Ran {
    int code;
    std::string out, err;
};
Ran ask(std::initializer_list<std::string_view> arguments, std::string input = "") {
    const std::vector<std::string_view> list(arguments);
    setenv("XDG_CACHE_HOME", (fs::temp_directory_path() / std::format("htpd-ask-test-{}", static_cast<long>(getpid())) / "usual").c_str(), 1);
    std::istringstream in(input);
    std::ostringstream out, err;
    const int code = run_ask(list, in, out, err);
    return {code, out.str(), err.str()};
}

TEST(ask_command_answers_with_the_page) {
    const std::string pdf = data_file("sample.pdf").string();
    const Ran one = ask({pdf, "What is the output current?", "--ocr", "off", "--model", "none", "--tokens", "60"});
    CHECK_EQ(one.code, 0);
    CHECK_EQ(one.out, "sample.pdf, 5 pages\n\n[p 3 | 3.1 Thermal derating]\nIf the temperature exceeds 85 \u00B0C, the controller shall reduce the "
                      "charging current unless emergency mode is enabled.\nIf the output current exceeds 180 A for more than 2 s, "
                      "the controller shall open the contactor.\n");
    const Ran two = ask({pdf, "--ocr", "off", "--model", "none"}, "output current\r\n\n  \nWhen does it reduce the current?\n");
    CHECK_EQ(two.code, 0);
    CHECK(two.out.starts_with("sample.pdf, 5 pages\n\nQuestion: output current\n[p 3 | "));
    CHECK(two.out.contains("\n\nQuestion: When does it reduce the current?\n[p "));
    CHECK(ask({pdf, "output current", "--ocr", "off", "--model", "none", "--times", "--no-cache"}).err.contains("passages "));
    const Ran data = ask({pdf, "output current", "--json", "--ocr", "off", "--model", "none"});
    CHECK(json::parse(data.out).has_value());
}

TEST(ask_command_takes_the_network_that_is_asked_for) {
    const std::string pdf = data_file("sample.pdf").string(), small = data_file("small_network.bin").string();
    const Ran one = ask({pdf, "output current", "--ocr", "off", "--model", small, "--json"});
    CHECK_EQ(one.code, 0);
    CHECK_EQ(one.err, "");
    const auto parts = [&](std::string_view read) {
        return std::ranges::count(ask({pdf, "output current", "--ocr", "off", "--model", small, "--gap", "1000000", "--read", read}).out, '[');
    };
    CHECK_EQ(parts("1"), 1);
    CHECK_EQ(parts("2"), 2);
    setenv("HTPD_MODEL", small.c_str(), 1);
    CHECK_EQ(ask({pdf, "output current", "--ocr", "off", "--json"}).out, one.out);
    const Ran none = ask({pdf, "output current", "--ocr", "off", "--model", "none", "--json"});   // only the words
    CHECK(none.code == 0 && none.err.empty() && none.out != one.out);
    setenv("HTPD_MODEL", "none", 1);
    CHECK_EQ(ask({pdf, "output current", "--ocr", "off", "--json"}).out, none.out);
    setenv("HTPD_MODEL", "/does/not/exist", 1);
    CHECK_EQ(ask({pdf, "output current", "--ocr", "off"}).code, 1);                     // never another one in silence
    CHECK_EQ(ask({pdf, "output current", "--ocr", "off", "--model", small}).code, 0);   // the option goes first
    unsetenv("HTPD_MODEL");
    if (SearchNetwork::built_in().empty()) CHECK(ask({pdf, "output current", "--ocr", "off"}).err.contains("only the words are compared"));
    else CHECK(SearchNetwork::read(SearchNetwork::built_in()).has_value());
}

TEST(ask_command_says_what_is_wrong) {
    const std::string pdf = data_file("sample.pdf").string();
    const fs::path dir = scratch("wrong");
    write(dir / "text.pdf", "this is no PDF");
    write(dir / "empty.pdf", "");
    write(dir / "damaged.htpd", "---\nhtpd_file: \"0.1\"\n");
    write(dir / "none.htpd", "---\nhtpd_file: \"0.1\"\n---\n");
    const auto fails = [&](std::initializer_list<std::string_view> arguments, int code, std::string_view message) {
        const Ran r = ask(arguments);
        if (r.code != code || !r.err.contains(message)) std::fprintf(stderr, "    exit %d: %s\n", r.code, r.err.c_str());
        CHECK_EQ(r.code, code);
        CHECK(r.err.contains(message));
        CHECK(r.out.empty());
    };
    fails({}, 2, "no file given");
    fails({pdf}, 2, "no question given");
    fails({pdf, ""}, 2, "the question is empty");
    fails({pdf, " ?! "}, 2, "the question is empty");
    fails({pdf, std::string(10'000, 'a')}, 2, "the question has 10000 characters; at most 2000");
    fails({pdf, "a", "--tokens", "0"}, 2, "--tokens must be");
    fails({pdf, "a", "--gap", "nan"}, 2, "--gap must be");
    fails({pdf, "a", "--read", "-1"}, 2, "--read must be");
    fails({pdf, "a", "--json", "--tokens"}, 2, "its value is missing");
    fails({pdf, "a", "--model", "/does/not/exist"}, 1, "cannot read '/does/not/exist'");
    fails({pdf, "a", "--model", pdf}, 1, "this is no search network of htpd");
    fails({pdf, "a", "--none", "1"}, 2, "unknown option '--none'");
    fails({"/does/not/exist.pdf", "a"}, 1, "does not exist");
    for (const char* name : {"text.pdf", "empty.pdf", "damaged.htpd"}) fails({(dir / name).string(), "a"}, 1, name);
    fails({(dir / "none.htpd").string(), "a"}, 1, "has no text");
    fails({dir.string(), "a"}, 1, "document.md");
    CHECK_EQ(ask({"--help"}).code, 0);
}

// ---- the server for AI programs (mcp.cpp) -----------------------------------

McpServer::Options server_options(const fs::path& root = HTPD_TEST_DATA) {
    McpServer::Options o;
    o.root = root;
    o.open.ocr = OcrMode::Off;
    return o;
}

TEST(ask_the_help_and_the_tool_name_the_real_default) {
    const std::string tokens = std::to_string(AskSettings{}.tokens);
    CHECK(ask({"--help"}).out.contains(std::format("and signs (default {})", tokens)));
    McpServer server(nullptr, server_options());
    CHECK(server.answer(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})").value_or("").contains(std::format("most per question ({})", tokens)));
}

// The text that a tool gives, with "error: " in front when it says so.
std::string tool(McpServer& server, std::string_view name, std::string_view arguments) {
    const auto line = server.answer(std::format(R"({{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{{"name":"{}","arguments":{}}}}})", name, arguments));
    const auto v = json::parse(line.value_or(""));
    const json::Value* const result = v ? v->find("result") : nullptr;
    if (result == nullptr) return "no result: " + line.value_or("nothing");
    return (result->find("isError")->flag ? "error: " : "") + result->find("content")->items.at(0).find("text")->text;
}

TEST(mcp_speaks_the_protocol) {
    McpServer server(nullptr, server_options());
    const auto version = [&](std::string_view asked) {
        const auto v = json::parse(server.answer(std::format(R"({{"jsonrpc":"2.0","id":"x","method":"initialize","params":{{"protocolVersion":"{}"}}}})", asked)).value_or(""));
        return v ? v->find("id")->text + " " + v->find("result")->find("protocolVersion")->text : "";
    };
    CHECK_EQ(version("2025-06-18"), "x 2025-06-18");
    CHECK_EQ(version("2024-11-05"), "x 2024-11-05");
    CHECK_EQ(version("2099-01-01"), "x 2025-06-18");
    CHECK_EQ(server.answer(R"({"jsonrpc":"2.0","id":7,"method":"ping"})").value_or(""), R"({"jsonrpc":"2.0","id":7,"result":{}})");
    const auto list = json::parse(server.answer(R"({"jsonrpc":"2.0","id":1,"method":"tools/list","params":{}})").value_or(""));
    REQUIRE(list.has_value());
    const std::vector<json::Value>& tools = list->find("result")->find("tools")->items;
    REQUIRE(tools.size() == 3);
    std::size_t length = 0;
    for (const json::Value& t : tools) length += count_tokens(t.find("name")->text + " " + t.find("description")->text);
    CHECK(length < 70);   // every AI pays for these words in every chat
    CHECK_EQ(tools[0].find("inputSchema")->find("required")->items.size(), std::size_t{2});
    for (const char* silent : {R"({"jsonrpc":"2.0","method":"notifications/initialized"})", R"({"jsonrpc":"2.0","id":3,"result":{}})", "", "  \r",
                               R"([{"jsonrpc":"2.0","method":"notifications/cancelled"}])"}) {
        CHECK(!server.answer(silent).has_value());
    }
    CHECK_EQ(server.answer(R"([{"jsonrpc":"2.0","id":1,"method":"ping"},{"method":"x"},{"jsonrpc":"2.0","id":2,"method":"ping"}])").value_or(""),
             R"([{"jsonrpc":"2.0","id":1,"result":{}},{"jsonrpc":"2.0","id":2,"result":{}}])");
}

TEST(mcp_wrong_messages_get_an_error_and_the_server_goes_on) {
    McpServer server(nullptr, server_options());
    const auto code = [&](std::string_view line) {
        const auto v = json::parse(server.answer(line).value_or(""));
        return v && v->find("error") != nullptr ? v->find("error")->find("code")->text + " " + json::write(*v->find("id")) : "";
    };
    CHECK_EQ(code("{"), "-32700 null");
    CHECK_EQ(code("\xFF"), "-32700 null");
    CHECK_EQ(code("[]"), "-32600 null");
    CHECK_EQ(code("7"), "-32600 null");
    CHECK_EQ(code(R"({"id":1})"), "-32600 1");
    CHECK_EQ(code(R"({"id":{},"method":"ping"})"), "-32600 null");
    CHECK_EQ(code(R"({"id":1,"method":5})"), "-32600 1");
    CHECK_EQ(code(R"({"id":1,"method":"resources/list"})"), "-32601 1");
    CHECK_EQ(code(R"({"id":1,"method":"tools/call"})"), "-32602 1");
    CHECK_EQ(code(R"({"id":1,"method":"tools/call","params":{"name":"rm"}})"), "-32602 1");
    CHECK_EQ(tool(server, "ask", "[]"), "error: 'questions' is missing");
    CHECK_EQ(tool(server, "ask", "null"), "error: 'questions' is missing");
    CHECK_EQ(tool(server, "ask", R"({"questions":["a"]})"), "error: 'file' is missing");
    CHECK_EQ(tool(server, "ask", R"({"file":"sample.pdf","questions":[1]})"), "error: 'questions' must be a list of texts");
    CHECK_EQ(tool(server, "ask", R"({"file":"sample.pdf","questions":["?"]})"), "error: the question is empty");
    CHECK_EQ(tool(server, "ask", R"({"file":"sample.pdf","questions":["a"],"tokens":0})"), "error: 'tokens' must be a number from 1 to 100000");
    CHECK(tool(server, "contents", R"({"file":"none.pdf"})").contains("does not exist"));
    CHECK(tool(server, "contents", R"({"file":"."})").starts_with("error: "));
    CHECK_EQ(tool(server, "read", R"({"file":"sample.pdf"})"), "error: give 'pages' or 'section'");
    CHECK_EQ(tool(server, "read", R"({"file":"sample.pdf","pages":"2","section":"2"})"), "error: give 'pages' or 'section'");
    for (const char* pages : {"x", "2-", "3-2", "0", "2,", "2 3", "-1", "99999999999"}) {
        CHECK(tool(server, "read", std::format(R"({{"file":"sample.pdf","pages":"{}"}})", pages)).starts_with("error: 'pages' must be"));
    }
    CHECK(tool(server, "read", R"({"file":"sample.pdf","pages":"77"})").starts_with("error: no text on these pages; 'sample.pdf' has 5"));
    CHECK_EQ(tool(server, "read", R"({"file":"sample.pdf","section":"9.9"})"), "error: no section '9.9'; see contents");
}

TEST(mcp_tools_give_the_text_with_its_pages) {
    McpServer server(nullptr, server_options());
    const std::string contents = tool(server, "contents", R"({"file":"sample.pdf"})");
    CHECK(contents.starts_with("sample.pdf, 5 pages\nFront matter (p 1)\n"));
    CHECK(contents.contains("\n2 Electrical characteristics (p 2-3)\n  2.1 Supply (p 2)\n    2.1.1 Limits (p 2)\n"));
    CHECK_EQ(tool(server, "read", R"({"file":"sample.pdf","section":"2.1.1"})"),
             "sample.pdf, 5 pages\n\n[p 2 | 2.1.1 Limits]\nParameter | Min | Typ | Max | Unit\nLogic supply voltage | 3.0 | 3.3 | 3.6 | V\n"
             "Coil supply voltage | 10.8 | 12.0 | 13.2 | V\nBus voltage | 200 | 400 | 480 | V\nOutput current | 0 |  | 200 | A\n");
    const std::string supply = tool(server, "read", R"({"file":"sample.pdf","section":"Section 2.1."})");
    CHECK(supply.contains("[p 2 | 2.1 Supply]") && supply.contains("[p 2 | 2.1.1 Limits]") && !supply.contains("2.2 Contactor"));   // with the sections below it
    for (const char* name : {"2.1 supply", "2.1 SUP", "Supply"}) CHECK_EQ(tool(server, "read", std::format(R"({{"file":"sample.pdf","section":"{}"}})", name)), supply);
    const std::string pages = tool(server, "read", R"({"file":"sample.pdf","pages":"3 - 4, 2"})");
    CHECK(pages.contains("[p 2 | ") && pages.contains("[p 3 | 3.1 Thermal derating]") && pages.contains("[p 4 | 3.1 Thermal derating]") && !pages.contains("[p 5"));
    CHECK_EQ(tool(server, "read", R"({"file":"sample.pdf","pages":5})"), tool(server, "read", R"({"file":"sample.pdf","pages":"5"})"));
    const std::string two = tool(server, "ask", R"({"file":"sample.pdf","questions":["output current","contactor coil"],"tokens":60})");
    CHECK(two.contains("\n\nQuestion: output current\n[p 3 | ") && two.contains("\n\nQuestion: contactor coil\n[p "));
    CHECK_EQ(tool(server, "ask", R"({"file":"sample.pdf","questions":"output current","tokens":60})"),
             ask({data_file("sample.pdf").string(), "output current", "--tokens", "60", "--ocr", "off", "--model", "none"}).out);   // the same as the command
}

TEST(mcp_a_long_text_comes_in_parts_and_a_changed_file_is_read_again) {
    const fs::path dir = scratch("server");
    std::string text, sections;
    for (int page = 1; page <= 30; ++page) {
        text += std::format("<!-- page {} -->\n\n", page);
        for (int i = 0; i < 100; ++i) text += "Some words that stand here. ";
        text += "\n\n";
    }
    for (int i = 0; i < 250; ++i) {
        sections += std::format("<!-- htpd section {{\"id\":\"c{}\",\"number\":null,\"pages\":[4,4,4],\"parent\":\"s1\"}} -->\n## [S{}] Sub {}\n\n<!-- page 31 -->\n\nx\n\n", i, i + 2, i);
    }
    write(dir / "a.htpd", single_file(text, sections));
    McpServer server(nullptr, server_options(dir));
    const std::string part = tool(server, "read", R"({"file":"a.htpd","pages":"2-30"})");
    CHECK(part.contains("[p 2, OCR | 1 First]") && part.ends_with("\nThe text goes on. Next: pages 11-30\n"));
    CHECK(tool(server, "read", R"({"file":"a.htpd","pages":"11-30"})").contains("[p 11 | "));
    const std::string contents = tool(server, "contents", R"({"file":"a.htpd"})");
    CHECK(contents.contains("1 First (p 1-4)\n") && contents.ends_with("These are 1 of 251 sections: the upper levels.\n"));
    write(dir / "a.htpd", single_file("<!-- page 1 -->\n\nNew."));
    CHECK(tool(server, "read", R"({"file":"a.htpd","pages":"1"})").ends_with("New.\n"));
}

TEST(mcp_contents_without_a_file_names_the_documents_of_the_folder) {
    const fs::path dir = scratch("server_folder");
    for (const char* file : {"b.PDF", "a/c.pdf", "a/d.htpd", "a/notes.txt", ".git/x.pdf", "e.htpd/document.md", "e.htpd/inside.pdf"}) {
        fs::create_directories((dir / file).parent_path());
        write(dir / file, "x");
    }
    McpServer server(nullptr, server_options(dir));
    CHECK_EQ(tool(server, "contents", "{}"), "4 documents\na/c.pdf\na/d.htpd\nb.PDF\ne.htpd\n");
    for (int i = 0; i < 230; ++i) write(dir / std::format("n{:03}.pdf", i), "x");
    const std::string many = tool(server, "contents", "{}");
    CHECK(many.starts_with("234 documents\n") && many.contains("\nn195.pdf\n") && !many.contains("n196.pdf") && many.ends_with("\nThese are the first 200.\n"));
    const fs::path none = scratch("server_folder_without");
    McpServer other(nullptr, server_options(none));
    CHECK_EQ(tool(other, "contents", "{}"), "error: no PDF and no .htpd file in the folder of the server; give the path of a file");
}

TEST(mcp_command_reads_line_by_line_until_the_end) {
    std::string input = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}\r\n\n" + std::string((16 << 20) + 10, ' ') + "\n{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"ping\"}";
    std::istringstream in(input);
    std::ostringstream out, err;
    const std::string small = data_file("small_network.bin").string();
    const std::vector<std::string_view> arguments = {"--root", HTPD_TEST_DATA, "--model", small, "--no-cache"};
    CHECK_EQ(run_mcp(arguments, in, out, err), 0);
    CHECK_EQ(out.str(), "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{}}\n{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,\"message\":\"the message is too long\"}}\n"
                        "{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{}}\n");
    CHECK_EQ(err.str(), "");
    for (const std::vector<std::string_view>& bad : {std::vector<std::string_view>{"--root", "/does/not/exist"}, {"--none"}, {"--root"}}) CHECK_EQ(run_mcp(bad, in, out, err), 2);
}

}  // namespace
