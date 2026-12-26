// HTPD - word pieces: how the search network sees a text. Small letters without accents, every sign stands alone, and a
// word that is not in the list is cut into the longest pieces that are ("dmcontrol" -> "dm", "##con", "##tro", "##l").
// The same as BERT does it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "htpd/types.hpp"

namespace htpd {

class WordPieces {
public:
    // `list`: one piece per line, its number is the line; "##" in front of a piece that goes on a word. It must hold
    // [UNK], [CLS] and [SEP]. The bytes must stay where they are.
    static Result<WordPieces> read(std::string_view list);

    std::size_t size() const { return entries_.size(); }
    int unknown() const { return unknown_; }   // [UNK], for a word that cannot be cut
    int start() const { return start_; }       // [CLS]
    int end() const { return end_; }           // [SEP]

    // The numbers of the pieces of a text; the first `most` of them.
    std::vector<int> cut(std::string_view text, std::size_t most = static_cast<std::size_t>(-1)) const;
    int find(std::string_view piece) const;    // its number, or -1

private:
    struct Entry {
        std::string_view text;   // without "##"
        bool goes_on;
    };
    int find(std::string_view text, bool goes_on) const;
    void cut_word(std::string_view word, std::vector<int>& out) const;

    std::vector<Entry> entries_;
    std::vector<std::int32_t> slots_;   // a hash table: numbers of entries, or -1
    std::size_t longest_ = 0;           // bytes
    int unknown_ = -1, start_ = -1, end_ = -1;
};

}  // namespace htpd
