// HTPD - word search over the passages of a document (BM25). Words are compared by their stems, so "started" finds
// "start", and in their plain form, so "I2C" finds "I²C". The words that only phrase a question ("what", "is", "the")
// are not searched.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "htpd/passages.hpp"

namespace htpd {

// The stems of a text, in their order, without the words that only phrase a question.
std::vector<std::string> search_stems(std::string_view text);

struct Hit {
    std::size_t passage = 0;
    float score = 0;
};

class WordSearch {
public:
    WordSearch(const Bundle& bundle, const std::vector<Passage>& passages, unsigned threads);

    // The passages that hold a word of the question, best first; at most `most`.
    std::vector<Hit> best(std::string_view question, std::size_t most) const;

private:
    std::vector<std::vector<std::uint64_t>> stems_;   // of each passage, as numbers: its text, the head and the title
    double mean_ = 0;                                  // stems of a passage, on average
};

}  // namespace htpd
