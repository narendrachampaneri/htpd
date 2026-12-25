// HTPD - `htpd ask`: a document and a question go in, the few passages that answer it come out, with their pages.
//
//     auto network = htpd::find_network({});
//     auto document = htpd::open_document("manual.pdf", {});
//     htpd::Search search(std::move(*document), network->get());
//     htpd::Answer answer = search.ask("How hot may it get?", {});
//     std::cout << htpd::answers_as_text(search.bundle(), std::span(&answer, 1));
//
// docs/ASK.md describes it. The text of a document is only ever handed on as text.
#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "htpd/bundle_reader.hpp"
#include "htpd/ocr.hpp"
#include "htpd/passages.hpp"
#include "htpd/search_network.hpp"
#include "htpd/word_search.hpp"

namespace htpd {

struct OpenOptions {
    std::string password;            // of an encrypted PDF
    OcrMode ocr = OcrMode::Auto;     // as for `htpd convert`
    OcrOptions ocr_options;
    std::filesystem::path cache;     // the folder where the text of a converted PDF is kept (cache.hpp); empty: nowhere
    std::function<void(int done, int total)> on_progress;   // while a PDF is converted: once per page
};

// Opens a PDF (it is converted in memory, or its text is taken from the cache), a single .htpd file or a bundle folder.
// The text of a PDF that was opened with a password is never kept.
Result<Bundle> open_document(const std::filesystem::path& file, const OpenOptions& options);

// The file of the search network that is asked for: `file`, else what the environment variable HTPD_MODEL names, else "".
std::filesystem::path network_named(const std::filesystem::path& file);
// That network, or the one that is part of the program when none is named. An empty pointer when the program has none, or
// when "none" is named: then only the word search is used.
Result<std::unique_ptr<SearchNetwork>> find_network(const std::filesystem::path& file);

struct AskSettings {
    std::size_t tokens = 700;        // at most this much for one question, measured with count_tokens
    std::size_t by_words = 100;      // candidates from the word search ...
    std::size_t by_meaning = 100;    // ... and from the finder of the search network
    std::optional<std::size_t> read; // so many of them, the best ones, are read by the first judge (0: all). Unset: as the
                                     // file of the network says
    std::optional<float> gap;        // a passage whose score is this far below the best one is not given. Unset: as the
                                     // file of the network says, else kGap
};

inline constexpr float kGap = 8;     // scores of the last judge

// Passages that stand one after the other in one section.
struct AnswerPart {
    int first_page = 0, last_page = 0;
    bool ocr = false;        // some of these pages were read by OCR
    std::string title;       // of the section
    std::string text;
    float score = 0;         // of its best passage
};

struct Answer {
    std::string question;
    std::vector<AnswerPart> parts;   // the best one first
    bool unsure = false;             // the document may not answer it: these are the closest passages
};

// One candidate, as the search ranks it.
struct Ranked {
    std::size_t passage = 0;
    float score = 0;
    bool judged = true;   // false: the last judge did not read it, so its score is of another kind
};

// The two lists of candidates as one. A passage gets 1 / (30 + place) for its place in each list, counted from 0: one that
// stands high in both comes first. The sum is its score. With equal sums the first list goes first.
std::vector<Ranked> fused(std::span<const std::size_t> by_words, std::span<const std::size_t> by_meaning);

// The list with the neighbours of its passages, in the same section. A passage is short, and what answers a question often
// stands beside the passage that has its words. So each one comes nearer to its better neighbour, by 0.3 of what lies between
// them; a neighbour that was not in the list had 0. With equal scores the order stays.
std::vector<Ranked> with_neighbours(std::span<const Ranked> ranked, const std::vector<Passage>& passages);

// The candidates that go into an answer: from the best one down, until the text is long enough or the score lies too far
// below the best one. The best passage is always there. Neighbours in one section become one part.
std::vector<AnswerPart> choose(const Bundle& bundle, const std::vector<Passage>& passages, std::span<const Ranked> ranked,
                               std::size_t tokens, float gap);

class Search {
public:
    // Without a network (nullptr) only the word search is used. `threads` 0: every processor, at most 8.
    explicit Search(Bundle bundle, const SearchNetwork* network = nullptr, unsigned threads = 0);

    const Bundle& bundle() const { return bundle_; }
    const std::vector<Passage>& passages() const { return passages_; }

    std::vector<Ranked> rank(std::string_view question, const AskSettings& settings) const;   // every candidate, best first
    Answer ask(std::string_view question, const AskSettings& settings) const;

private:
    Bundle bundle_;
    std::vector<Passage> passages_;
    const SearchNetwork* network_;
    unsigned threads_;
    WordSearch words_;
    std::vector<std::vector<int>> pieces_;   // of every passage, for the network
    std::vector<float> meanings_;            // of every passage, one after the other
};

// Why this is no question that can be answered, or "".
std::string wrong_question(std::string_view question);

// For people and for AI models: "manual.pdf, 119 pages", then "[p 18 | 3.2. Reset Control]" and the text, part by part.
std::string answers_as_text(const Bundle& bundle, std::span<const Answer> answers);
std::string answers_as_json(const Bundle& bundle, std::span<const Answer> answers);

// For reading on: the whole text of the wanted pages of the wanted sections, one part for each page of each section.
std::vector<AnswerPart> parts_by_page(const Bundle& bundle, const std::function<bool(std::size_t section, int page)>& wanted);
std::string part_as_text(const AnswerPart& part);    // "[p 18 | 3.2. Reset Control]" and the text
std::string first_line(const Bundle& bundle);        // "manual.pdf, 119 pages"

// The command `htpd ask`: its arguments without "ask". Returns the exit code.
int run_ask(std::span<const std::string_view> arguments, std::istream& in, std::ostream& out, std::ostream& err);

}  // namespace htpd
