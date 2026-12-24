// The tests of `htpd ask` and of what it is built from. The harness is in harness.hpp, main() in test_main.cpp.
#include <cstdint>
#include <string>
#include <string_view>

#include "../src/unicode_tables.hpp"
#include "harness.hpp"
#include "htpd/unicode.hpp"

using namespace htpd;

namespace {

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

}  // namespace
