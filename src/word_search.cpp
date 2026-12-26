#include "htpd/word_search.hpp"

#include <algorithm>
#include <cmath>
#include <set>

#include "htpd/unicode.hpp"
#include "parallel.hpp"

namespace htpd {

namespace {

constexpr double kFrequent = 1.2, kLength = 0.6;   // k1 and b of BM25

constexpr std::string_view kQuestionWords[] = {
    "a", "an", "and", "are", "as", "at", "be", "by", "can", "do", "does", "for", "from", "has", "have", "how", "i", "if", "in", "is", "it", "its",
    "of", "on", "or", "that", "the", "this", "to", "was", "what", "when", "where", "which", "who", "why", "will", "with"};

bool phrases_a_question(std::string_view word) {
    return word.size() <= 5 && std::ranges::binary_search(kQuestionWords, word);
}

// One end less ("ing", "ed", "ly", "s"), then an "e" less: "saves", "saved" and "save" are "sav". `letters`: not bytes.
void make_stem(std::string& w, std::size_t letters) {
    for (const std::string_view end : {"ing", "ed", "ly", "s"}) {
        if (w.ends_with(end) && letters >= end.size() + 3) {
            w.resize(w.size() - end.size());
            letters -= end.size();
            break;
        }
    }
    if (w.ends_with('e') && letters >= 4) w.pop_back();
}

// Calls take(stem) for every word that counts.
template <class Take>
void for_each_stem(std::string_view text, const Take& take) {
    std::string word;
    if (std::ranges::all_of(text, [](char c) { return static_cast<unsigned char>(c) < 0x80; })) {
        for (std::size_t i = 0; i <= text.size(); ++i) {
            const char c = i < text.size() ? text[i] : ' ';
            if (c >= 'A' && c <= 'Z') word += static_cast<char>(c + 32);
            else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') word += c;
            else if (!word.empty()) {
                if (!phrases_a_question(word)) {
                    make_stem(word, word.size());
                    take(word);
                }
                word.clear();
            }
        }
        return;
    }
    const std::u32string plain = unicode::nfkc(unicode::from_utf8(text));
    for (std::size_t from = 0; from < plain.size();) {
        std::size_t end = from;
        while (end < plain.size() && unicode::is_word(plain[end])) ++end;
        if (end > from) {
            const std::u32string small = unicode::lower(std::u32string_view(plain).substr(from, end - from));
            word = unicode::to_utf8(small);
            if (!phrases_a_question(word)) {
                make_stem(word, small.size());
                take(word);
            }
        }
        from = end + 1;
    }
}

std::uint64_t number_of(std::string_view s) {   // FNV-1a: two stems never have the same number in practice
    std::uint64_t h = 0xCBF29CE484222325u;
    for (const char c : s) h = (h ^ static_cast<unsigned char>(c)) * 0x100000001B3u;
    return h;
}

}  // namespace

std::vector<std::string> search_stems(std::string_view text) {
    std::vector<std::string> out;
    for_each_stem(text, [&](const std::string& stem) { out.push_back(stem); });
    return out;
}

WordSearch::WordSearch(const Bundle& bundle, const std::vector<Passage>& passages, unsigned threads) : stems_(passages.size()) {
    constexpr std::size_t kPart = 64;   // passages at once
    parallel((passages.size() + kPart - 1) / kPart, threads, [&](std::size_t part) {
        for (std::size_t i = part * kPart; i < std::min(passages.size(), (part + 1) * kPart); ++i) {
            const Passage& p = passages[i];
            std::vector<std::uint64_t>& to = stems_[i];
            to.reserve(p.tokens + 16);
            const auto take = [&](const std::string& stem) { to.push_back(number_of(stem)); };
            for_each_stem(p.text, take);
            for_each_stem(p.head, take);
            for_each_stem(last_title(bundle.sections[p.section].title), take);
        }
    });
    std::size_t all = 0;
    for (const auto& s : stems_) all += s.size();
    mean_ = static_cast<double>(all) / static_cast<double>(std::max<std::size_t>(1, stems_.size()));
}

std::vector<Hit> WordSearch::best(std::string_view question, std::size_t most) const {
    std::set<std::uint64_t> words;   // each word once, always in the same order: the sums are the same in every run
    for_each_stem(question, [&](const std::string& stem) { words.insert(number_of(stem)); });
    std::vector<double> score(stems_.size(), 0.0);
    std::vector<std::uint32_t> times(stems_.size());
    for (const std::uint64_t word : words) {
        std::size_t holders = 0;
        for (std::size_t i = 0; i < stems_.size(); ++i) {
            times[i] = static_cast<std::uint32_t>(std::ranges::count(stems_[i], word));
            holders += times[i] > 0;
        }
        const double rare = std::log(1 + (static_cast<double>(stems_.size() - holders) + 0.5) / (static_cast<double>(holders) + 0.5));
        for (std::size_t i = 0; holders > 0 && i < stems_.size(); ++i) {
            if (times[i] == 0) continue;
            const double f = times[i], length = static_cast<double>(stems_[i].size()) / mean_;
            score[i] += rare * f * (kFrequent + 1) / (f + kFrequent * (1 - kLength + kLength * length));
        }
    }
    std::vector<Hit> hits;
    for (std::size_t i = 0; i < score.size(); ++i) {
        if (score[i] > 0) hits.push_back({i, static_cast<float>(score[i])});
    }
    // By the exact score; passages alike in the order of the document.
    const std::size_t n = std::min(most, hits.size());
    std::ranges::partial_sort(hits, hits.begin() + static_cast<std::ptrdiff_t>(n), [&](const Hit& a, const Hit& b) {
        return score[a.passage] != score[b.passage] ? score[a.passage] > score[b.passage] : a.passage < b.passage;
    });
    hits.resize(n);
    return hits;
}

}  // namespace htpd
