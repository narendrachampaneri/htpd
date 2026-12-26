// HTPD - small text helpers. All strings are UTF-8.
#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace htpd::text {

// Append one code point as UTF-8. Invalid code points become U+FFFD.
void append_utf8(std::string& out, char32_t cp);

// Decode the code point starting at s[i] and advance i. Invalid bytes yield
// U+FFFD and advance by one byte, so the loop always terminates.
char32_t decode_utf8(std::string_view s, std::size_t& i);

// UTF-16LE bytes (as PDFium returns them) -> UTF-8. Stops at a NUL unit.
std::string utf16le_to_utf8(std::span<const unsigned char> bytes);

// Valid UTF-8 without control characters (they become U+FFFD or are dropped).
// Used for text that does not come from the PDF text layer, e.g. file names.
std::string sanitize_utf8(std::string_view s);

// Where to cut `s` so that `most` bytes stay at most and no character is cut in two.
std::size_t cut_at(std::string_view s, std::size_t most);

std::string to_lower_ascii(std::string_view s);

// Trim and collapse every run of whitespace to one space.
std::string collapse_spaces(std::string_view s);

// "5.2.1  Clock-Tree (PLL)" -> "521clocktreepll". Used to compare a bookmark
// title with page text while ignoring spacing, case and punctuation.
std::string skeleton(std::string_view s);

// File-name safe: lower-case ASCII letters, digits and '-'. Never empty.
std::string slugify(std::string_view s, std::size_t max_len = 60);

// Double-quoted YAML scalar, safe for any input.
std::string yaml_quote(std::string_view s);

// Escape the characters that would break "[text](url)".
std::string md_link_text(std::string_view s);

// Body text must stay body text: a backslash in front of the first character
// keeps a Markdown reader from taking the paragraph for structure. Nothing
// else is escaped, so the text reads as it stands in the PDF.
std::string md_paragraph(std::string_view s);

// The fence of a block of literal text: at least three backticks, and more
// than the text has in a row anywhere, so the text cannot end its own block.
std::string md_fence(std::string_view s);

// `s` as inline code; also right when the text has backticks in it.
std::string md_code_span(std::string_view s);

// Letters and signs of the Indian scripts; not the danda (। ॥), which ends a sentence.
constexpr bool is_indic(char32_t c) { return c >= 0x0900 && c <= 0x0DFF && c != 0x0964 && c != 0x0965; }

bool is_letter(char32_t c);   // an ASCII letter, or a non-ASCII character that is no punctuation
bool is_all_digits(std::string_view s);
std::size_t word_count(std::string_view s);
std::size_t letter_count(std::string_view s);   // ASCII letters + all non-ASCII letters
bool ends_with_sentence_punct(std::string_view s);

// A title without the codes of a web page, to look for it on the page of the PDF: "&gamma;" and "&#947;" are "γ" there.
// The other names go. Most of them stand for signs ("&ndash;"), which skeleton() leaves out; with the name of an accented
// letter the title is not found, and stays as it is.
std::string without_html_codes(std::string_view title);

}  // namespace htpd::text
