// HTPD - passages: the text of a document in pieces of some sentences, or of some rows of a table, that can stand
// alone. `htpd ask` searches them and gives back the few that answer a question.
//
// The search network was trained on pieces cut in exactly this way, so the rules may only change together with it.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "htpd/bundle_reader.hpp"

namespace htpd {

// The number of words and signs: the measure for the length of a text that the whole project uses
// (reader/htpd_reader/tokens.py). An AI counts about 1.3 times as many tokens.
std::size_t count_tokens(std::string_view text);

struct Passage {
    std::size_t section = 0;   // index into Bundle::sections
    std::size_t block = 0;     // which block of the section it comes from
    int page = 0, last_page = 0;   // they differ only in a table that was joined over a page break
    BundleBlock::Kind kind = BundleBlock::Kind::Paragraph;
    bool first = true;         // the first piece of its block
    std::string head;          // of a table: its first row, which names the columns
    std::string text;
    std::size_t tokens = 0;    // count_tokens(text)
};

inline constexpr std::size_t kPassageTokens = 70;   // a piece ends before it gets longer than this

// A paragraph is cut between sentences, a table and a listing between lines. One long sentence stays in one piece.
std::vector<Passage> cut_passages(const Bundle& bundle, std::size_t most = kPassageTokens);

// The page of a line "<!-- page 12 -->", which stands between two rows of a table that was joined over a page break; else 0.
int page_mark(std::string_view line);

// The title of a section as the search sees it: what stands behind the last " > ".
std::string_view last_title(std::string_view title);

// What the search network reads of a passage: the title, the head of the table and the text.
std::string passage_for_network(const Bundle& bundle, const Passage& passage);

}  // namespace htpd
