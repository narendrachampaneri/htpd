#include "htpd/ask.hpp"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <fstream>
#include <functional>
#include <system_error>
#include <unordered_map>

#include "htpd/cache.hpp"
#include "htpd/converter.hpp"
#include "htpd/json.hpp"
#include "htpd/sha256.hpp"
#include "htpd/text.hpp"
#include "htpd/unicode.hpp"
#include "parallel.hpp"

namespace htpd {

namespace fs = std::filesystem;

namespace {

// Text of a document for a screen or an AI: no control characters, so that it can never steer the screen.
std::string shown(std::string_view s, bool one_line) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size();) {
        const char32_t c = text::decode_utf8(s, i);
        if (c == U'\n' || c == U'\t') out += one_line ? ' ' : static_cast<char>(c);
        else if (c >= 0x20 && (c < 0x7F || c > 0x9F)) text::append_utf8(out, c);
    }
    return out;
}

// Neighbours as one text. The pieces of one block are put together again: a long paragraph is one line. A piece of a table
// has the row that names the columns above it.
std::string joined_text(std::span<const Passage> run) {
    std::string out;
    for (std::size_t i = 0; i < run.size(); ++i) {
        const Passage& p = run[i];
        const bool goes_on = i > 0 && run[i - 1].last_block == p.block;
        if (i > 0) out += goes_on && p.kind == BundleBlock::Kind::Paragraph ? ' ' : '\n';
        if (!goes_on && !p.head.empty() && p.head != p.text && (p.first || p.kind == BundleBlock::Kind::Table)) {
            out += p.head;
            out += '\n';
        }
        out += p.text;
    }
    if (!out.contains("<!-- page ")) return out;
    std::string rows;   // a joined table: the marks between its rows are no rows
    for (std::size_t from = 0; from <= out.size();) {
        const std::size_t end = std::min(out.find('\n', from), out.size());
        const std::string_view line = std::string_view(out).substr(from, end - from);
        if (page_mark(line) == 0) {
            if (!rows.empty()) rows += '\n';
            rows += line;
        }
        from = end + 1;
    }
    return rows;
}

std::string head_line(const AnswerPart& p) {   // [p 18-19, OCR | 3.2. Reset Control]
    std::string out = p.first_page == p.last_page ? std::format("[p {}", p.first_page) : std::format("[p {}-{}", p.first_page, p.last_page);
    if (p.ocr) out += ", OCR";
    if (!p.title.empty()) out += " | " + p.title;
    return out + "]";
}

// Passages first ... end-1 of one section as one part.
AnswerPart part_of(const Bundle& bundle, const std::vector<Passage>& passages, std::size_t first, std::size_t end) {
    const BundleSection& section = bundle.sections[passages[first].section];
    AnswerPart part;
    part.first_page = passages[first].page;
    part.last_page = passages[first].last_page;
    for (std::size_t i = first; i < end; ++i) {
        part.first_page = std::min(part.first_page, passages[i].page);
        part.last_page = std::max(part.last_page, passages[i].last_page);
    }
    part.ocr = std::ranges::any_of(section.ocr_pages, [&](int page) { return page >= part.first_page && page <= part.last_page; });
    part.title = shown(section.title, true);
    part.text = shown(joined_text(std::span(passages).subspan(first, end - first)), false);
    return part;
}

// `picked` is in the order of the document. The parts come in that order, too.
std::vector<AnswerPart> parts_of(const Bundle& bundle, const std::vector<Passage>& passages, const std::vector<Ranked>& picked) {
    std::vector<AnswerPart> parts;
    for (std::size_t i = 0; i < picked.size();) {
        const std::size_t first = picked[i].passage;
        float score = picked[i].score;
        std::size_t end = first;
        for (; i < picked.size() && picked[i].passage == end && passages[end].section == passages[first].section; ++i, ++end) score = std::max(score, picked[i].score);
        parts.push_back(part_of(bundle, passages, first, end));
        parts.back().score = score;
    }
    return parts;
}

std::size_t length_of(const std::vector<AnswerPart>& parts) {
    std::size_t n = 0;
    for (const AnswerPart& p : parts) n += count_tokens(head_line(p)) + count_tokens(p.text);
    return n;
}

constexpr std::size_t kLongestQuestion = 2000;   // characters
constexpr std::size_t kPart = 64;                // passages that one processor takes at once

bool better(const Ranked& a, const Ranked& b) { return a.score != b.score ? a.score > b.score : a.passage < b.passage; }

}  // namespace

Result<Bundle> open_document(const fs::path& file, const OpenOptions& options) {
    std::error_code ec;
    if (fs::is_directory(file, ec)) return read_bundle_folder(file);
    if (!fs::exists(file, ec)) return fail(std::format("'{}' does not exist", file.string()));
    if (!fs::is_regular_file(file, ec)) return fail(std::format("'{}' is not a file", file.string()));
    const std::string name = text::sanitize_utf8(file.filename().string());
    {
        std::ifstream in(file, std::ios::binary);
        std::string start(kSingleFileStart.size(), '\0');
        in.read(start.data(), static_cast<std::streamsize>(start.size()));
        if (start == kSingleFileStart) {
            auto content = read_file_bytes(file);
            if (!content) return std::unexpected(content.error());
            return read_single_file(*content, name);
        }
    }
    std::string key;
    const TextCache cache(options.cache);
    if (!options.cache.empty() && options.password.empty()) {
        const auto digest = sha256_file(file);
        if (!digest) return std::unexpected(digest.error());
        key = digest->sha256_hex;
        if (options.ocr == OcrMode::Off) key += "-no-ocr";
        else if (options.ocr_options.language != "eng") key += "-" + options.ocr_options.language;
        const auto kept = cache.find(key);
        // Pictures that nobody could read then may be read now.
        if (kept && (!kept->pictures_unread || options.ocr == OcrMode::Off || !find_ocr(options.ocr_options).available)) {
            if (auto bundle = read_single_file(kept->text, name)) {
                bundle->source_file = name;   // the same PDF may have had another name
                return bundle;
            }
        }
    }
    ConvertOptions convert;
    convert.input = file;
    convert.password = options.password;
    convert.ocr = options.ocr;
    convert.ocr_options = options.ocr_options;
    convert.on_progress = options.on_progress;
    auto converted = convert_in_memory(convert);
    if (!converted) return std::unexpected(converted.error());
    auto bundle = read_single_file(converted->text, name);
    const OcrReport& ocr = converted->report.ocr;
    if (bundle && !key.empty()) cache.store(key, {std::move(converted->text), ocr.pages_unread + ocr.pictures_unread > 0});
    const bool has_text = bundle && std::ranges::any_of(bundle->sections, [](const BundleSection& s) { return !s.blocks.empty(); });
    if (bundle && !has_text && ocr.pages_unread > 0) {
        return fail(std::format("'{}' has no text: its pages are pictures (scans). Install the free Tesseract OCR program to read them "
                                "(Ubuntu: sudo apt install tesseract-ocr)", name));
    }
    return bundle;
}

std::vector<Ranked> fused(std::span<const std::size_t> by_words, std::span<const std::size_t> by_meaning) {
    struct Sum { std::size_t passage; double sum; };
    std::vector<Sum> sums;                              // in the order in which the lists name the passages
    std::unordered_map<std::size_t, std::size_t> at;    // where a passage stands in `sums`
    for (const auto list : {by_words, by_meaning}) {
        for (std::size_t place = 0; place < list.size(); ++place) {
            const auto [it, is_new] = at.try_emplace(list[place], sums.size());
            if (is_new) sums.push_back({list[place], 0});
            sums[it->second].sum += 1.0 / static_cast<double>(30 + place);
        }
    }
    std::ranges::stable_sort(sums, std::greater{}, &Sum::sum);
    std::vector<Ranked> out;
    for (const Sum& s : sums) out.push_back({s.passage, static_cast<float>(s.sum), false});
    return out;
}

std::vector<Ranked> with_neighbours(std::span<const Ranked> ranked, const std::vector<Passage>& passages) {
    const auto beside = [&](std::size_t i) {
        std::vector<std::size_t> out;
        if (i > 0 && passages[i - 1].section == passages[i].section) out.push_back(i - 1);
        if (i + 1 < passages.size() && passages[i + 1].section == passages[i].section) out.push_back(i + 1);
        return out;
    };
    std::vector<Ranked> out(ranked.begin(), ranked.end());
    std::unordered_map<std::size_t, float> own;   // the score that each one came with
    for (const Ranked& r : ranked) own.emplace(r.passage, r.score);
    for (const Ranked& r : ranked) {
        for (const std::size_t i : beside(r.passage)) {
            if (own.emplace(i, 0.0f).second) out.push_back({i, 0, false});
        }
    }
    for (Ranked& r : out) {
        float best = r.score;
        for (const std::size_t i : beside(r.passage)) {
            if (const auto it = own.find(i); it != own.end()) best = std::max(best, it->second);
        }
        r.score += 0.3f * (best - r.score);
    }
    std::ranges::stable_sort(out, std::greater{}, &Ranked::score);
    return out;
}

std::vector<AnswerPart> choose(const Bundle& bundle, const std::vector<Passage>& passages, std::span<const Ranked> ranked, std::size_t tokens,
                               float gap) {
    std::vector<Ranked> picked;   // in the order of the document
    std::vector<AnswerPart> parts;
    for (const Ranked& r : ranked) {
        if (!picked.empty() && (!r.judged || !(r.score >= ranked.front().score - gap))) break;
        std::vector<Ranked> more = picked;
        more.insert(std::ranges::upper_bound(more, r.passage, {}, &Ranked::passage), r);
        std::vector<AnswerPart> longer = parts_of(bundle, passages, more);
        if (!picked.empty() && length_of(longer) > tokens) continue;   // a shorter one may still fit
        picked = std::move(more);
        parts = std::move(longer);
    }
    std::ranges::stable_sort(parts, std::greater{}, &AnswerPart::score);
    return parts;
}

fs::path network_named(const fs::path& file) {
    const char* const named = std::getenv("HTPD_MODEL");
    return !file.empty() || named == nullptr ? file : fs::path(named);
}

Result<std::unique_ptr<SearchNetwork>> find_network(const fs::path& file) {
    const fs::path path = network_named(file);
    if (path == "none" || (path.empty() && SearchNetwork::built_in().empty())) return std::unique_ptr<SearchNetwork>();
    auto network = path.empty() ? SearchNetwork::read(SearchNetwork::built_in()) : SearchNetwork::open(path);
    if (!network) return std::unexpected(network.error());
    return std::make_unique<SearchNetwork>(std::move(*network));
}

Search::Search(Bundle bundle, const SearchNetwork* network, unsigned threads)
    : bundle_(std::move(bundle)), passages_(cut_passages(bundle_)), network_(network), threads_(processors(threads)),
      words_(bundle_, passages_, threads_) {
    if (network_ == nullptr) return;
    const std::size_t width = network_->finder_width();
    pieces_.resize(passages_.size());
    meanings_.resize(passages_.size() * width);
    parallel((passages_.size() + kPart - 1) / kPart, threads_, [&](std::size_t part) {
        for (std::size_t i = part * kPart; i < std::min(passages_.size(), (part + 1) * kPart); ++i) {
            pieces_[i] = network_->pieces(passage_for_network(bundle_, passages_[i]));
            std::ranges::copy(network_->meaning(pieces_[i]), meanings_.begin() + static_cast<std::ptrdiff_t>(i * width));
        }
    });
}

std::vector<Ranked> Search::rank(std::string_view question, const AskSettings& settings) const {
    const std::vector<Hit> hits = words_.best(question, settings.by_words);
    std::vector<Ranked> ranked;
    if (network_ == nullptr) {
        for (const Hit& hit : hits) ranked.push_back({hit.passage, hit.score, true});
        return ranked;
    }

    // The candidates: the best of the word search and the best of the finder.
    std::vector<std::size_t> by_words, by_meaning;
    for (const Hit& hit : hits) by_words.push_back(hit.passage);
    const std::vector<int> pieces = network_->pieces(question);
    const std::vector<float> asked = network_->meaning(pieces);
    if (std::ranges::any_of(asked, [](float x) { return x != 0; })) {
        std::vector<Ranked> close(passages_.size());
        for (std::size_t i = 0; i < close.size(); ++i) {
            close[i] = {i, network_->likeness(asked, std::span(meanings_).subspan(i * asked.size(), asked.size())), false};
        }
        const std::size_t most = std::min(settings.by_meaning, close.size());
        std::ranges::partial_sort(close, close.begin() + static_cast<std::ptrdiff_t>(most), better);
        for (std::size_t i = 0; i < most; ++i) by_meaning.push_back(close[i].passage);
    }
    ranked = with_neighbours(fused(by_words, by_meaning), passages_);

    // The judges: the first one reads the best candidates, each other one what the one before handed on. The rest stays
    // behind, in the order it had.
    const std::size_t most = settings.read.value_or(network_->candidates());
    std::size_t reads = most > 0 ? std::min(most, ranked.size()) : ranked.size();
    for (std::size_t judge = 0; judge < network_->judges() && reads > 0; ++judge) {
        std::vector<std::span<const int>> texts;
        for (std::size_t i = 0; i < reads; ++i) texts.emplace_back(pieces_[ranked[i].passage]);
        const std::vector<float> scores = network_->scores(judge, pieces, texts, threads_);
        for (std::size_t i = 0; i < reads; ++i) ranked[i].score = scores[i];
        std::sort(ranked.begin(), ranked.begin() + static_cast<std::ptrdiff_t>(reads), better);
        if (const std::size_t keep = network_->keep(judge); keep > 0 && judge + 1 < network_->judges()) reads = std::min(reads, keep);
    }
    for (std::size_t i = 0; i < reads; ++i) ranked[i].judged = true;
    return ranked;
}

Answer Search::ask(std::string_view question, const AskSettings& settings) const {
    Answer answer;
    answer.question = question;
    const std::vector<Ranked> ranked = rank(question, settings);
    if (ranked.empty()) return answer;
    const float best = ranked.front().score;
    // The scores of the word search have no fixed size: there, half of the best one is far below it.
    const float usual = network_ != nullptr ? network_->gap().value_or(kGap) : best / 2;
    answer.parts = choose(bundle_, passages_, ranked, settings.tokens, settings.gap.value_or(usual));
    answer.unsure = network_ != nullptr && network_->unsure_below() && best < *network_->unsure_below();
    return answer;
}

std::string wrong_question(std::string_view question) {
    const std::u32string s = unicode::from_utf8(question);
    if (std::ranges::none_of(s, [](char32_t c) { return unicode::is_word(c); })) return "the question is empty";
    if (s.size() > kLongestQuestion) {
        return std::format("the question has {} characters; at most {} can be read", s.size(), kLongestQuestion);
    }
    return {};
}

std::vector<AnswerPart> parts_by_page(const Bundle& bundle, const std::function<bool(std::size_t section, int page)>& wanted) {
    std::vector<AnswerPart> parts;
    for (std::size_t s = 0; s < bundle.sections.size(); ++s) {
        const BundleSection& section = bundle.sections[s];
        bool goes_on = false;   // the last part is of this section
        const auto add = [&](std::string_view text, int page) {
            if (!wanted(s, page)) return;
            if (!goes_on || parts.back().first_page != page) {
                const bool ocr = std::ranges::find(section.ocr_pages, page) != section.ocr_pages.end();
                parts.push_back({.first_page = page, .last_page = page, .ocr = ocr, .title = shown(section.title, true), .text = {}});
                goes_on = true;
            } else {
                parts.back().text += '\n';
            }
            parts.back().text += shown(text, false);
        };
        for (const BundleBlock& block : section.blocks) {
            if (block.kind == BundleBlock::Kind::Paragraph || !block.text.contains("<!-- page ")) {
                add(block.text, block.page);
                continue;
            }
            int page = block.page;   // a table that was joined over a page break
            for (std::size_t from = 0; from <= block.text.size();) {
                const std::size_t end = std::min(block.text.find('\n', from), block.text.size());
                const std::string_view row = std::string_view(block.text).substr(from, end - from);
                if (const int mark = page_mark(row); mark > 0) page = mark;
                else add(row, page);
                from = end + 1;
            }
        }
    }
    return parts;
}

std::string part_as_text(const AnswerPart& part) { return head_line(part) + "\n" + part.text + "\n"; }

std::string first_line(const Bundle& bundle) {
    return std::format("{}, {} page{}\n", shown(bundle.source_file, true), bundle.pages, bundle.pages == 1 ? "" : "s");
}

std::string answers_as_text(const Bundle& bundle, std::span<const Answer> answers) {
    std::string out = first_line(bundle);
    for (const Answer& a : answers) {
        out += '\n';
        if (answers.size() > 1) out += "Question: " + shown(a.question, true) + "\n";
        if (a.parts.empty()) out += "No passage matches the words of the question.\n";
        else if (a.unsure) out += "The document may not answer this. The closest passages:\n";
        for (std::size_t i = 0; i < a.parts.size(); ++i) {
            if (i > 0) out += '\n';
            out += part_as_text(a.parts[i]);
        }
    }
    return out;
}

std::string answers_as_json(const Bundle& bundle, std::span<const Answer> answers) {
    std::string out = std::format("{{\"file\":{},\"pages\":{},\"answers\":[", json::quote(shown(bundle.source_file, true)), bundle.pages);
    for (std::size_t i = 0; i < answers.size(); ++i) {
        const Answer& a = answers[i];
        out += std::format("{}{{\"question\":{},\"unsure\":{},\"passages\":[", i > 0 ? "," : "", json::quote(a.question), a.unsure || a.parts.empty());
        for (std::size_t k = 0; k < a.parts.size(); ++k) {
            const AnswerPart& p = a.parts[k];
            out += std::format("{}{{\"pages\":[{},{}],\"ocr\":{},\"section\":{},\"score\":{:.4f},\"text\":{}}}", k > 0 ? "," : "", p.first_page,
                               p.last_page, p.ocr, json::quote(p.title), p.score, json::quote(p.text));
        }
        out += "]}";
    }
    return out + "]}\n";
}

}  // namespace htpd
