// HTPD - `htpd ask`: a document and a question go in, the few passages that answer it come out, with their pages.
//
//     auto document = htpd::open_document("manual.pdf", {});
//     htpd::Search search(std::move(*document), nullptr);
//     htpd::Answer answer = search.ask("How hot may it get?", {});
//     std::cout << htpd::answers_as_text(search.bundle(), std::span(&answer, 1));
//
// docs/ASK.md describes it. The text of a document is only ever handed on as text.
#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "htpd/bundle_reader.hpp"
#include "htpd/ocr.hpp"
#include "htpd/passages.hpp"
#include "htpd/word_search.hpp"

namespace htpd {

struct OpenOptions {
    std::string password;            // of an encrypted PDF
    OcrMode ocr = OcrMode::Auto;     // as for `htpd convert`
    OcrOptions ocr_options;
    std::function<void(int done, int total)> on_progress;   // while a PDF is converted: once per page
};

// Opens a PDF (it is converted in memory), a single .htpd file or a bundle folder.
Result<Bundle> open_document(const std::filesystem::path& file, const OpenOptions& options);

struct AskSettings {
    std::size_t tokens = 700;        // at most this much for one question, measured with count_tokens
    std::size_t by_words = 100;      // candidates from the word search ...
    std::size_t by_meaning = 100;    // ... and from the finder of the search network
    std::optional<float> gap;        // a passage whose score is this far below the best one is not given
    std::optional<float> unsure_below;   // the best score is below this: the document may not answer the question
};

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

// The candidates that go into an answer: from the best one down, until the text is long enough or the score lies too far
// below the best one. The best passage is always there. Neighbours in one section become one part.
std::vector<AnswerPart> choose(const Bundle& bundle, const std::vector<Passage>& passages, std::span<const Ranked> ranked,
                               std::size_t tokens, float gap);

class Search {
public:
    explicit Search(Bundle bundle, unsigned threads = 0);

    const Bundle& bundle() const { return bundle_; }
    const std::vector<Passage>& passages() const { return passages_; }

    std::vector<Ranked> rank(std::string_view question, const AskSettings& settings) const;   // every candidate, best first
    Answer ask(std::string_view question, const AskSettings& settings) const;

private:
    Bundle bundle_;
    std::vector<Passage> passages_;
    WordSearch words_;
};

// Why this is no question that can be answered, or "".
std::string wrong_question(std::string_view question);

// For people and for AI models: "manual.pdf, 119 pages", then "[p 18 | 3.2. Reset Control]" and the text, part by part.
std::string answers_as_text(const Bundle& bundle, std::span<const Answer> answers);
std::string answers_as_json(const Bundle& bundle, std::span<const Answer> answers);

// The command `htpd ask`: its arguments without "ask". Returns the exit code.
int run_ask(std::span<const std::string_view> arguments, std::istream& in, std::ostream& out, std::ostream& err);

}  // namespace htpd
