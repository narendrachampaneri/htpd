#include "htpd/ask.hpp"

#include <algorithm>
#include <format>
#include <fstream>
#include <functional>
#include <system_error>

#include "htpd/converter.hpp"
#include "htpd/json.hpp"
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

// Neighbours as one text. The pieces of one block are put together again; a piece of a table has the row that names the
// columns above it.
std::string joined_text(std::span<const Passage> run) {
    std::string out;
    for (std::size_t i = 0; i < run.size(); ++i) {
        const Passage& p = run[i];
        const bool goes_on = i > 0 && run[i - 1].block == p.block;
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

// `picked`: numbers of passages, in the order of the document. The parts come in that order, too.
std::vector<AnswerPart> parts_of(const Bundle& bundle, const std::vector<Passage>& passages, const std::vector<Ranked>& picked) {
    std::vector<AnswerPart> parts;
    for (std::size_t i = 0; i < picked.size();) {
        const std::size_t first = picked[i].passage;
        const BundleSection& section = bundle.sections[passages[first].section];
        AnswerPart part;
        part.first_page = part.last_page = passages[first].page;
        part.title = shown(section.title, true);
        part.score = picked[i].score;
        std::size_t next = first;
        for (; i < picked.size() && picked[i].passage == next && passages[next].section == passages[first].section; ++i, ++next) {
            part.first_page = std::min(part.first_page, passages[next].page);
            part.last_page = std::max(part.last_page, passages[next].last_page);
            part.score = std::max(part.score, picked[i].score);
        }
        part.ocr = std::ranges::any_of(section.ocr_pages, [&](int page) { return page >= part.first_page && page <= part.last_page; });
        part.text = shown(joined_text(std::span(passages).subspan(first, next - first)), false);
        parts.push_back(std::move(part));
    }
    return parts;
}

std::size_t length_of(const std::vector<AnswerPart>& parts) {
    std::size_t n = 0;
    for (const AnswerPart& p : parts) n += count_tokens(head_line(p)) + count_tokens(p.text);
    return n;
}

constexpr std::size_t kLongestQuestion = 2000;   // characters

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
    ConvertOptions convert;
    convert.input = file;
    convert.password = options.password;
    convert.ocr = options.ocr;
    convert.ocr_options = options.ocr_options;
    convert.on_progress = options.on_progress;
    auto converted = convert_in_memory(convert);
    if (!converted) return std::unexpected(converted.error());
    auto bundle = read_single_file(converted->text, name);
    const bool has_text = bundle && std::ranges::any_of(bundle->sections, [](const BundleSection& s) { return !s.blocks.empty(); });
    if (bundle && !has_text && converted->report.ocr.pages_unread > 0) {
        return fail(std::format("'{}' has no text: its pages are pictures (scans). Install the free Tesseract OCR program to read them "
                                "(Ubuntu: sudo apt install tesseract-ocr)", name));
    }
    return bundle;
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

Search::Search(Bundle bundle, unsigned threads)
    : bundle_(std::move(bundle)), passages_(cut_passages(bundle_)), words_(bundle_, passages_, processors(threads)) {}

std::vector<Ranked> Search::rank(std::string_view question, const AskSettings& settings) const {
    std::vector<Ranked> out;
    for (const Hit& hit : words_.best(question, settings.by_words)) out.push_back({hit.passage, hit.score, true});
    return out;
}

Answer Search::ask(std::string_view question, const AskSettings& settings) const {
    Answer answer;
    answer.question = question;
    const std::vector<Ranked> ranked = rank(question, settings);
    // Without the network the scores are those of the word search: half of the best one is far below it.
    const float gap = settings.gap.value_or(ranked.empty() ? 0.0f : ranked.front().score / 2);
    answer.parts = choose(bundle_, passages_, ranked, settings.tokens, gap);
    answer.unsure = !ranked.empty() && settings.unsure_below && ranked.front().score < *settings.unsure_below;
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

std::string answers_as_text(const Bundle& bundle, std::span<const Answer> answers) {
    std::string out = std::format("{}, {} page{}\n", shown(bundle.source_file, true), bundle.pages, bundle.pages == 1 ? "" : "s");
    for (const Answer& a : answers) {
        out += '\n';
        if (answers.size() > 1) out += "Question: " + shown(a.question, true) + "\n";
        if (a.parts.empty()) out += "No word of the question stands in the document.\n";
        else if (a.unsure) out += "The document may not answer this. The closest passages:\n";
        for (std::size_t i = 0; i < a.parts.size(); ++i) {
            if (i > 0) out += '\n';
            out += head_line(a.parts[i]) + "\n" + a.parts[i].text + "\n";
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
