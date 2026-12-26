// HTPD - what is known about the characters of Unicode: which are letters, how a capital is written small, of which
// characters another one is made.
//
// The search network of `htpd ask` was trained on text that Python cut into words and pieces. These functions say the
// same as Python does (str.isalnum, str.isspace, str.lower, unicodedata.normalize), for every character: a checksum
// over all of them is compared in the tests. The tables are made by scripts/make_unicode.py.
#pragma once

#include <string>
#include <string_view>

namespace htpd::unicode {

bool is_word(char32_t c);          // a letter, a digit, a number sign (½) or "_": \w of a regular expression
bool is_space(char32_t c);         // any kind of space: \s
bool is_mark(char32_t c);          // stands on the letter before it (category Mn)
bool is_punctuation(char32_t c);   // categories P...
bool is_control(char32_t c);       // categories Cc and Cf

std::u32string from_utf8(std::string_view s);
std::string to_utf8(std::u32string_view s);
bool is_utf8(std::string_view s);   // no wrong byte anywhere

// Small letters. "Σ" becomes "ς" at the end of a word.
std::u32string lower(std::u32string_view s);
// Every letter with an accent as letter and accent (NFD).
std::u32string nfd(std::u32string_view s);
// The plain forms: "ﬁ" -> "fi", "²" -> "2", letter and accent -> one letter (NFKC).
std::u32string nfkc(std::u32string_view s);

}  // namespace htpd::unicode
