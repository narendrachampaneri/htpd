// The tests of `htpd ask` and of what it is built from. The harness is in harness.hpp, main() in test_main.cpp.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <unistd.h>   // getpid

#include "../src/unicode_tables.hpp"
#include "harness.hpp"
#include "htpd/ask.hpp"
#include "htpd/bundle_reader.hpp"
#include "htpd/converter.hpp"
#include "htpd/json.hpp"
#include "htpd/passages.hpp"
#include "htpd/unicode.hpp"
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
    CHECK(v->find("none") == nullptr && v->items.empty());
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
    for (const Passage& p : cut_passages(b, most)) out += std::format("{}{}:{}{}{}", out.empty() ? "" : " / ", p.page, p.head, p.head.empty() ? "" : ">", p.text);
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
    CHECK_EQ(pieces({{Paragraph, "A.  B", 1}, {Paragraph, "C", 2}}), "1:A. B / 2:C");   // every block for itself
}

TEST(passages_rows_have_the_first_row_as_their_head) {
    using enum BundleBlock::Kind;
    CHECK_EQ(pieces({{Table, "N | V\na | 1\nb | 2\nc | 3", 5}}, 6), "5:N | V>a | 1\nb | 2 / 5:N | V>c | 3");
    CHECK_EQ(pieces({{Table, "N | V", 5}}), "5:N | V>N | V");                       // one row is head and text
    CHECK_EQ(pieces({{Code, "int a;\nint b;", 5}}, 3), "5:int a; / 5:int b;");
    CHECK_EQ(pieces({{Table, "N | V\na | 1\n<!-- page 6 -->\nb | 2\nc | 3", 5}}, 12), "5:N | V>a | 1\n<!-- page 6 --> / 6:N | V>b | 2\nc | 3");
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

TEST(answer_ends_at_the_budget_and_far_below_the_best_score) {
    using enum BundleBlock::Kind;
    const Bundle b = bundle_of({{"A", {{Paragraph, "One two three four five. Six. Seven eight nine ten eleven. Twelve.", 1}}}});
    CHECK_EQ(chosen(b, {{0, 5}, {2, 4}}, 1, 9), "[p 1 | A]\nOne two three four five.\n");             // the best one is always there
    CHECK_EQ(chosen(b, {{0, 5}, {2, 4}, {1, 3}}, 14, 9), "[p 1 | A]\nOne two three four five. Six.\n");   // the second is too long, the third is not
    CHECK_EQ(chosen(b, {{0, 5}, {1, 3.1f}, {3, 2.9f}}, 700, 2), "[p 1 | A]\nOne two three four five. Six.\n");
    CHECK_EQ(chosen(b, {{0, 5}, {1, 5, false}}, 700, 9), "[p 1 | A]\nOne two three four five.\n");    // its score is of another kind
    CHECK_EQ(chosen(b, {}, 700, 9), "No word of the question stands in the document.\n");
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

// ---- the command `htpd ask` (ask_command.cpp) -------------------------------

struct Ran {
    int code;
    std::string out, err;
};
Ran ask(std::initializer_list<std::string_view> arguments, std::string input = "") {
    const std::vector<std::string_view> list(arguments);
    std::istringstream in(input);
    std::ostringstream out, err;
    const int code = run_ask(list, in, out, err);
    return {code, out.str(), err.str()};
}

TEST(ask_command_answers_with_the_page) {
    const std::string pdf = data_file("sample.pdf").string();
    const Ran one = ask({pdf, "What is the output current?", "--ocr", "off", "--tokens", "60"});
    CHECK_EQ(one.code, 0);
    CHECK_EQ(one.out, "sample.pdf, 5 pages\n\n[p 3 | 3.1 Thermal derating]\nIf the output current exceeds 180 A for more than 2 s, "
                      "the controller shall open the contactor.\n");
    const Ran two = ask({pdf, "--ocr", "off"}, "output current\r\n\n  \nWhen does it reduce the current?\n");
    CHECK_EQ(two.code, 0);
    CHECK(two.out.starts_with("sample.pdf, 5 pages\n\nQuestion: output current\n[p 3 | "));
    CHECK(two.out.contains("\n\nQuestion: When does it reduce the current?\n[p "));
    const Ran data = ask({pdf, "output current", "--json", "--ocr", "off"});
    CHECK(json::parse(data.out).has_value());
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
    fails({pdf, "a", "--json", "--tokens"}, 2, "its value is missing");
    fails({pdf, "a", "--none", "1"}, 2, "unknown option '--none'");
    fails({"/does/not/exist.pdf", "a"}, 1, "does not exist");
    for (const char* name : {"text.pdf", "empty.pdf", "damaged.htpd"}) fails({(dir / name).string(), "a"}, 1, name);
    fails({(dir / "none.htpd").string(), "a"}, 1, "has no text");
    fails({dir.string(), "a"}, 1, "document.md");
    CHECK_EQ(ask({"--help"}).code, 0);
}

}  // namespace
