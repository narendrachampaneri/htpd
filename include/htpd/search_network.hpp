// HTPD - the search network of `htpd ask`. It has two parts:
//
//   the finder   a table with some numbers for every word piece. The sum over a text says what the text is about, so two
//                texts about one thing are close to each other also when they share no word. It is fast: every passage of
//                the document is compared with the question.
//   the judges   one to four small BERT networks. Each reads the question together with a passage and gives a score.
//                The first one reads the best candidates. When there is a next one, which is larger, it reads the best of those.
//
// The file (docs/ASK.md, "The file of the network"): "HTPDNN1\n", four bytes with the length of the head, the head
// (JSON), zeros up to a multiple of 64, then the tables, at the places that the head names. All sizes come from there.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "htpd/types.hpp"
#include "htpd/word_pieces.hpp"

namespace htpd {

namespace net {
struct Kernels;
class Judge;
}

class SearchNetwork {
public:
    // Reads the bytes of a file. They must stay where they are, and unchanged.
    static Result<SearchNetwork> read(std::string_view file);
    static Result<SearchNetwork> open(const std::filesystem::path& file);
    // The network that is part of the program; nothing when it was built without one.
    static std::string_view built_in();

    SearchNetwork(SearchNetwork&&) noexcept;
    SearchNetwork& operator=(SearchNetwork&&) noexcept;
    ~SearchNetwork();

    const std::string& info() const { return info_; }                      // what the file says about itself
    std::optional<float> unsure_below() const { return unsure_below_; }    // a best score below it: the answer may not be there
    std::optional<float> gap() const { return gap_; }                      // AskSettings::gap, when the file sets it
    std::size_t candidates() const { return candidates_; }                 // how many the first judge reads at most (0: all of them)

    std::vector<int> pieces(std::string_view text) const { return pieces_.cut(text); }

    // The finder: what a text is about, as `finder_width` numbers whose squares add up to 1 (all 0 for a text without a known piece).
    std::size_t finder_width() const { return finder_width_; }
    std::vector<float> meaning(std::span<const int> pieces) const;
    float likeness(std::span<const float> a, std::span<const float> b) const;   // from -1 to 1: 1 is the same

    // The judges, in the order they work. `keep`: how many candidates one hands on (the last one: 0).
    std::size_t judges() const { return judges_.size(); }
    std::size_t keep(std::size_t judge) const;
    // The score of every passage for this question.
    std::vector<float> scores(std::size_t judge, std::span<const int> question, std::span<const std::span<const int>> passages, unsigned threads) const;

    // Uses the sums built for this kind of processor ("AVX-512", "AVX2", "plain") instead of the fastest. For tests.
    bool use_kernels(std::string_view name);
    std::string_view kernels() const;

private:
    SearchNetwork();

    std::vector<char> owned_;   // the bytes of a file opened with open()
    std::string info_;
    std::optional<float> unsure_below_, gap_;
    std::size_t candidates_ = 0;
    WordPieces pieces_;
    std::size_t question_most_ = 0, all_most_ = 0;   // pieces: of the question, and of question and passage together
    std::size_t finder_width_ = 0;
    std::vector<std::int32_t> finder_row_;           // of each piece, or -1
    const std::int8_t* finder_words_ = nullptr;
    std::vector<float> finder_step_;
    const net::Kernels* kernels_ = nullptr;
    std::vector<std::unique_ptr<net::Judge>> judges_;
};

}  // namespace htpd
