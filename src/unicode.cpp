#include "htpd/unicode.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "htpd/text.hpp"
#include "unicode_tables.hpp"

namespace htpd::unicode {

namespace {

namespace t = tables;

// The entry of a sorted table whose range [first, last] holds c, or nullptr.
template <class R>
const R* range_of(std::span<const R> table, char32_t c) {
    const auto it = std::ranges::lower_bound(table, c, {}, &R::last);
    return it != table.end() && it->first <= c ? &*it : nullptr;
}

// What a character is made of, or nothing.
std::u32string_view parts_of(std::span<const t::Parts> table, char32_t c) {
    const auto it = std::ranges::lower_bound(table, c, {}, &t::Parts::character);
    if (it == table.end() || it->character != c) return {};
    return {t::kPool.data() + it->start, it->size};
}

std::uint8_t combining(char32_t c) {
    if (c < 0x300) return 0;
    const t::ClassRange* r = range_of(t::kClass, c);
    return r == nullptr ? std::uint8_t{0} : r->combining;
}

// The Korean syllables are made of two or three letters by a rule.
constexpr char32_t kSyllable = 0xAC00, kLead = 0x1100, kVowel = 0x1161, kTail = 0x11A7;
constexpr char32_t kLeads = 19, kVowels = 21, kTails = 28, kSyllables = kLeads * kVowels * kTails;

std::u32string decompose(std::u32string_view s, bool compatible) {
    std::u32string out;
    out.reserve(s.size() + 8);
    for (const char32_t c : s) {
        if (c < 0xA0) {
            out.push_back(c);
            continue;
        }
        if (c >= kSyllable && c < kSyllable + kSyllables) {
            const char32_t i = c - kSyllable;
            out.push_back(kLead + i / (kVowels * kTails));
            out.push_back(kVowel + i % (kVowels * kTails) / kTails);
            if (i % kTails != 0) out.push_back(kTail + i % kTails);
            continue;
        }
        std::u32string_view parts = compatible ? parts_of(t::kCompatible, c) : std::u32string_view{};
        if (parts.empty()) parts = parts_of(t::kCanonical, c);
        if (parts.empty()) out.push_back(c);
        else out += parts;
    }
    // Several marks on one letter: always in the same order.
    for (std::size_t i = 0; i < out.size();) {
        if (combining(out[i]) == 0) {
            ++i;
            continue;
        }
        std::size_t end = i + 1;
        while (end < out.size() && combining(out[end]) != 0) ++end;
        std::stable_sort(out.begin() + static_cast<std::ptrdiff_t>(i), out.begin() + static_cast<std::ptrdiff_t>(end),
                         [](char32_t a, char32_t b) { return combining(a) < combining(b); });
        i = end;
    }
    return out;
}

// The one character that two make, or 0.
char32_t joined(char32_t a, char32_t b) {
    if (a >= kLead && a < kLead + kLeads && b >= kVowel && b < kVowel + kVowels) {
        return kSyllable + ((a - kLead) * kVowels + (b - kVowel)) * kTails;
    }
    if (a >= kSyllable && a < kSyllable + kSyllables && (a - kSyllable) % kTails == 0 && b > kTail && b < kTail + kTails) {
        return a + (b - kTail);
    }
    const auto it = std::ranges::lower_bound(t::kPair, std::pair(a, b), {}, [](const t::Pair& p) { return std::pair(p.first, p.second); });
    return it != t::kPair.end() && it->first == a && it->second == b ? it->made : 0;
}

// Whether the Σ at s[i] ends a word: a letter stands before it and none after it (signs like ' in between do not count).
bool ends_word(std::u32string_view s, std::size_t i) {
    std::size_t k = i;
    while (k > 0 && range_of(t::kSkipped, s[k - 1]) != nullptr) --k;
    if (k == 0 || range_of(t::kCased, s[k - 1]) == nullptr) return false;
    for (k = i + 1; k < s.size() && range_of(t::kSkipped, s[k]) != nullptr;) ++k;
    return k == s.size() || range_of(t::kCased, s[k]) == nullptr;
}

}  // namespace

bool is_word(char32_t c) { return range_of(t::kWord, c) != nullptr; }
bool is_space(char32_t c) { return range_of(t::kSpace, c) != nullptr; }
bool is_mark(char32_t c) { return c >= 0x300 && range_of(t::kMark, c) != nullptr; }
bool is_punctuation(char32_t c) { return range_of(t::kPunctuation, c) != nullptr; }
bool is_control(char32_t c) { return range_of(t::kControl, c) != nullptr; }

std::u32string from_utf8(std::string_view s) {
    std::u32string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) out.push_back(text::decode_utf8(s, i));
    return out;
}

std::string to_utf8(std::u32string_view s) {
    std::string out;
    out.reserve(s.size());
    for (const char32_t c : s) text::append_utf8(out, c);
    return out;
}

bool is_utf8(std::string_view s) {
    for (std::size_t i = 0; i < s.size();) {
        if (static_cast<unsigned char>(s[i]) < 0x80) {
            ++i;
            continue;
        }
        const std::size_t from = i;
        if (text::decode_utf8(s, i) == 0xFFFD && s.substr(from, i - from) != "\xEF\xBF\xBD") return false;
    }
    return true;
}

std::u32string lower(std::u32string_view s) {
    std::u32string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char32_t c = s[i];
        if (c < 0x80) {
            out.push_back(c >= U'A' && c <= U'Z' ? c + 32 : c);
        } else if (c == 0x130) {   // the only capital with two small characters: "i" and a dot
            out += U"i\u0307";
        } else if (c == 0x3A3) {
            out.push_back(ends_word(s, i) ? 0x3C2 : 0x3C3);
        } else if (const t::LowerRun* r = range_of(t::kLower, c); r != nullptr && (c - r->first) % static_cast<char32_t>(r->step) == 0) {
            out.push_back(static_cast<char32_t>(static_cast<std::int32_t>(c) + r->add));
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::u32string nfd(std::u32string_view s) { return decompose(s, false); }

std::u32string nfkc(std::u32string_view s) {
    const std::u32string parts = decompose(s, true);
    std::u32string out;
    out.reserve(parts.size());
    std::size_t base = std::u32string::npos;   // the letter that the next marks stand on
    std::uint8_t before = 0;                   // the class of the last mark that stayed behind it
    for (const char32_t c : parts) {
        const std::uint8_t k = combining(c);
        if (base != std::u32string::npos && (base + 1 == out.size() || before < k)) {
            if (const char32_t one = joined(out[base], c); one != 0) {
                out[base] = one;
                continue;
            }
        }
        if (k == 0) base = out.size();
        before = k;
        out.push_back(c);
    }
    return out;
}

}  // namespace htpd::unicode
