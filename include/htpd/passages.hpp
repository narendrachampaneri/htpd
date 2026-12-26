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
    std::size_t block = 0, last_block = 0;   // the blocks of the section that its first and its last line come from
    int page = 0, last_page = 0;             // the pages of its first and its last line
    BundleBlock::Kind kind = BundleBlock::Kind::Paragraph;
    bool first = true;         // of a table or a listing: the first piece of its block
    std::string head;          // of a table: its first row, which names the columns
    std::string text;          // paragraphs that stand together: one per line
    std::size_t tokens = 0;    // count_tokens(text)
};

inline constexpr std::size_t kPassageTokens = 70;   // a piece ends before it gets longer than this

// Short paragraphs and the items of a list stand together, one per line, until the passage is full. One that ends with ":"
// keeps what follows it. A long paragraph is cut between sentences, a table and a listing between lines; one long sentence
// stays in one piece. A passage never goes over two sections, and a table or a listing never shares one with other text.
std::vector<Passage> cut_passages(const Bundle& bundle, std::size_t most = kPassageTokens);

// The page of a line "<!-- page 12 -->", which stands between two rows of a table that was joined over a page break; else 0.
int page_mark(std::string_view line);

// The title of a section as the search sees it: what stands behind the last " > ".
std::string_view last_title(std::string_view title);

// What the search network reads of a passage: the title, the head of the table and the text.
std::string passage_for_network(const Bundle& bundle, const Passage& passage);

}  // namespace htpd
