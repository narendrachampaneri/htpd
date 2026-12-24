#include "htpd/words.hpp"

#include <cstddef>

#include "htpd/text.hpp"

namespace htpd {

namespace {

constexpr bool is_ascii(char c) { return static_cast<unsigned char>(c) < 0x80; }
constexpr bool is_ascii_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// The letters at the start of `s`.
std::string_view first_word(std::string_view s) {
    std::size_t end = 0;
    for (std::size_t i = 0; i < s.size(); end = i) {
        if (is_ascii(s[i])) {   // nearly always, and much faster than decoding
            if (!is_ascii_letter(s[i])) break;
            ++i;
        } else if (!text::is_letter(text::decode_utf8(s, i))) {
            break;
        }
    }
    return s.substr(0, end);
}

// The letters at the end of `s`.
std::string_view last_word(std::string_view s) {
    std::size_t begin = s.size();
    while (begin > 0) {
        std::size_t i = begin - 1;
        while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;   // the first byte of the character
        std::size_t after = i;
        if (!text::is_letter(text::decode_utf8(s, after))) break;
        begin = i;
    }
    return s.substr(begin);
}

// A capital or a digit beside the hyphen belongs to a name ("RS-" / "485", "GPIO-" / "Port").
constexpr bool can_break_at(char c) { return (c >= 'a' && c <= 'z') || !is_ascii(c); }

}  // namespace

void WholeWords::add(std::string_view line) {
    std::string before;   // the word that a hyphen joins to the next one
    for (std::size_t i = 0; i < line.size();) {
        const std::string word = text::to_lower_ascii(first_word(line.substr(i)));
        if (word.empty()) {
            before.clear();
            text::decode_utf8(line, i);
            continue;
        }
        i += word.size();
        if (!before.empty()) words_.insert(before + '-' + word);
        before.clear();
        if (i < line.size() && line[i] == '-') {
            ++i;
            if (i == line.size() || line[i] == ' ') continue;   // the first half of a broken word
            before = word;
        }
        words_.insert(word);
    }
}

bool WholeWords::is_broken(std::string_view before, std::string_view line) const {
    if (before.size() < 2 || before.back() != '-' || line.empty()) return false;
    before.remove_suffix(1);
    if (!can_break_at(before.back()) || !can_break_at(line.front())) return false;
    const std::string head = text::to_lower_ascii(last_word(before)), rest = text::to_lower_ascii(first_word(line));
    if (head.empty() || rest.empty()) return false;
    return words_.contains(head + rest) && !words_.contains(head + '-' + rest);
}

}  // namespace htpd
