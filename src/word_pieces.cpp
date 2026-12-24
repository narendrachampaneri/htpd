#include "htpd/word_pieces.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <string>

#include "htpd/unicode.hpp"

namespace htpd {

namespace {

constexpr std::size_t kLongestWord = 100;   // characters: a longer word is unknown

std::size_t hash_of(std::string_view s, bool goes_on) {
    std::uint64_t h = goes_on ? 0x9E3779B97F4A7C15u : 0x2545F4914F6CDD1Du;
    while (s.size() >= 8) {
        std::uint64_t v;
        std::memcpy(&v, s.data(), 8);
        h = (h ^ v) * 0xFF51AFD7ED558CCDu;
        h ^= h >> 32;
        s.remove_prefix(8);
    }
    std::uint64_t v = s.size() + 1;
    for (const char c : s) v = v << 8 | static_cast<unsigned char>(c);
    h = (h ^ v) * 0xFF51AFD7ED558CCDu;
    return static_cast<std::size_t>(h ^ (h >> 32));
}

constexpr bool is_ascii_letter_or_digit(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

}  // namespace

Result<WordPieces> WordPieces::read(std::string_view list) {
    WordPieces w;
    for (std::size_t from = 0; from <= list.size();) {
        const std::size_t end = std::min(list.find('\n', from), list.size());
        std::string_view piece = list.substr(from, end - from);
        const bool goes_on = piece.size() > 2 && piece.starts_with("##");
        if (goes_on) piece.remove_prefix(2);
        w.entries_.push_back({piece, goes_on});
        w.longest_ = std::max(w.longest_, piece.size());
        from = end + 1;
        if (w.entries_.size() > 10'000'000) return fail("the list of word pieces is too long");
    }
    w.slots_.assign(std::bit_ceil(w.entries_.size() * 2 + 2), -1);
    const std::size_t mask = w.slots_.size() - 1;
    for (std::size_t i = 0; i < w.entries_.size(); ++i) {
        const Entry& e = w.entries_[i];
        std::size_t at = hash_of(e.text, e.goes_on) & mask;
        while (w.slots_[at] >= 0) {
            const Entry& other = w.entries_[static_cast<std::size_t>(w.slots_[at])];
            if (other.text == e.text && other.goes_on == e.goes_on) break;   // twice in the list: the last one counts
            at = (at + 1) & mask;
        }
        w.slots_[at] = static_cast<std::int32_t>(i);
    }
    w.unknown_ = w.find("[UNK]");
    w.start_ = w.find("[CLS]");
    w.end_ = w.find("[SEP]");
    if (w.unknown_ < 0 || w.start_ < 0 || w.end_ < 0) return fail("the list of word pieces has no [UNK], [CLS] or [SEP]");
    return w;
}

int WordPieces::find(std::string_view text, bool goes_on) const {
    const std::size_t mask = slots_.size() - 1;
    for (std::size_t at = hash_of(text, goes_on) & mask; slots_[at] >= 0; at = (at + 1) & mask) {
        const Entry& e = entries_[static_cast<std::size_t>(slots_[at])];
        if (e.text == text && e.goes_on == goes_on) return slots_[at];
    }
    return -1;
}

int WordPieces::find(std::string_view piece) const {
    const bool goes_on = piece.size() > 2 && piece.starts_with("##");
    return find(goes_on ? piece.substr(2) : piece, goes_on);
}

void WordPieces::cut_word(std::string_view word, std::vector<int>& out) const {
    const std::size_t before = out.size();
    const auto inside = [&](std::size_t i) { return i < word.size() && (static_cast<unsigned char>(word[i]) & 0xC0) == 0x80; };   // of a character
    std::size_t letters = 0;
    for (std::size_t i = 0; i < word.size(); ++i) letters += !inside(i);
    for (std::size_t from = 0; from < word.size() && letters <= kLongestWord;) {
        std::size_t end = std::min(word.size(), from + longest_);
        while (inside(end)) --end;
        int piece = -1;
        while (end > from && (piece = find(word.substr(from, end - from), from > 0)) < 0) {
            do --end;
            while (inside(end));
        }
        if (piece < 0) break;
        out.push_back(piece);
        from = end;
        if (from == word.size()) return;
    }
    out.resize(before);
    out.push_back(unknown_);
}

std::vector<int> WordPieces::cut(std::string_view text, std::size_t most) const {
    std::vector<int> out;
    std::string word;
    const auto end_word = [&] {
        if (!word.empty()) cut_word(word, out);
        word.clear();
    };
    if (std::ranges::all_of(text, [](char c) { return static_cast<unsigned char>(c) < 0x80; })) {
        for (std::size_t i = 0; i < text.size() && out.size() < most; ++i) {
            const auto c = static_cast<unsigned char>(text[i]);
            if (is_ascii_letter_or_digit(c)) {
                word += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
            } else if (c != 0) {   // a NUL is left out, also inside a word
                end_word();
                if (c > ' ' && c < 0x7F) cut_word(text.substr(i, 1), out);
            }
        }
    } else {
        const std::u32string plain = unicode::nfd(unicode::lower(unicode::from_utf8(text)));
        for (std::size_t i = 0; i < plain.size() && out.size() < most; ++i) {
            const char32_t c = plain[i];
            if (c == 0 || c == 0xFFFD || unicode::is_mark(c)) continue;
            if (unicode::is_space(c) || unicode::is_control(c)) {
                end_word();
            } else if (unicode::is_punctuation(c) || std::u32string_view(U"$+<=>^`|~").contains(c) || (c >= 0x4E00 && c <= 0x9FFF)) {
                end_word();
                cut_word(unicode::to_utf8(std::u32string_view(&c, 1)), out);
            } else {
                word += unicode::to_utf8(std::u32string_view(&c, 1));
            }
        }
    }
    end_word();
    if (out.size() > most) out.resize(most);
    return out;
}

}  // namespace htpd
