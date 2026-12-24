#include "htpd/passages.hpp"

#include <charconv>

#include "htpd/text.hpp"
#include "htpd/unicode.hpp"

namespace htpd {

namespace {

constexpr bool is_ascii_word(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}
constexpr bool is_ascii_space(unsigned char c) { return (c >= 9 && c <= 13) || (c >= 28 && c <= 32); }

// The sentences of a paragraph. The space between two of them is in neither: it follows one of . ! ? ; : and a capital,
// a digit, a quotation mark, a bracket, a bullet or a dash follows it.
std::vector<std::string_view> sentences(std::string_view s) {
    std::vector<std::string_view> out;
    std::size_t from = 0;
    for (std::size_t i = 0; i < s.size();) {
        const std::size_t at = i;
        const char32_t c = text::decode_utf8(s, i);
        if (c != U'.' && c != U'!' && c != U'?' && c != U';' && c != U':') continue;
        std::size_t next = i;
        for (std::size_t k = i; k < s.size() && unicode::is_space(text::decode_utf8(s, k));) next = k;
        if (next == i || next == s.size()) continue;
        std::size_t k = next;
        const char32_t d = text::decode_utf8(s, k);
        if ((d >= U'A' && d <= U'Z') || (d >= U'0' && d <= U'9') || d == U'\u201C' || d == U'"' || d == U'(' || d == U'\u2022' || d == U'-') {
            out.push_back(s.substr(from, at + 1 - from));
            from = i = next;
        }
    }
    out.push_back(s.substr(from));
    return out;
}

std::vector<std::string_view> lines_of(std::string_view s) {
    std::vector<std::string_view> out;
    std::size_t from = 0;
    for (std::size_t end; (end = s.find('\n', from)) != std::string_view::npos; from = end + 1) out.push_back(s.substr(from, end - from));
    out.push_back(s.substr(from));
    return out;
}

}  // namespace

std::size_t count_tokens(std::string_view s) {
    std::size_t n = 0;
    bool in_word = false;
    for (std::size_t i = 0; i < s.size();) {
        const auto b = static_cast<unsigned char>(s[i]);
        bool word = false, space = false;
        if (b < 0x80) {
            ++i;
            word = is_ascii_word(b);
            space = is_ascii_space(b);
        } else {
            const char32_t c = text::decode_utf8(s, i);
            word = unicode::is_word(c);
            space = !word && unicode::is_space(c);
        }
        n += word ? !in_word : !space;
        in_word = word;
    }
    return n;
}

std::vector<Passage> cut_passages(const Bundle& bundle, std::size_t most) {
    std::vector<Passage> out;
    for (std::size_t s = 0; s < bundle.sections.size(); ++s) {
        const std::vector<BundleBlock>& blocks = bundle.sections[s].blocks;
        for (std::size_t b = 0; b < blocks.size(); ++b) {
            const BundleBlock& block = blocks[b];
            const bool paragraph = block.kind == BundleBlock::Kind::Paragraph;
            std::vector<std::string_view> parts = paragraph ? sentences(block.text) : lines_of(block.text);
            std::string_view head;
            if (!paragraph && block.text.contains('|')) {   // rows of cells: the first one names the columns
                head = parts.front();
                if (parts.size() > 1) parts.erase(parts.begin());
            }
            Passage piece{s, b, block.page, block.page, block.kind, true, std::string(head), {}, 0};
            int page = block.page;
            bool open = false;
            for (const std::string_view part : parts) {
                const std::size_t n = count_tokens(part);
                if (open && piece.tokens + n > most) {
                    out.push_back(piece);
                    piece.first = open = false;
                    piece.page = page;
                    piece.text.clear();
                    piece.tokens = 0;
                }
                if (open) piece.text += paragraph ? ' ' : '\n';
                piece.text += part;
                piece.tokens += n;
                if (const int mark = paragraph ? 0 : page_mark(part); mark > 0) page = mark;
                piece.last_page = page;
                open = true;
            }
            out.push_back(std::move(piece));
        }
    }
    return out;
}

int page_mark(std::string_view line) {
    constexpr std::string_view kBefore = "<!-- page ", kAfter = " -->";
    if (!line.starts_with(kBefore) || !line.ends_with(kAfter) || line.size() <= kBefore.size() + kAfter.size()) return 0;
    line = line.substr(kBefore.size(), line.size() - kBefore.size() - kAfter.size());
    int page = 0;
    const auto [end, ec] = std::from_chars(line.data(), line.data() + line.size(), page);
    return ec == std::errc{} && end == line.data() + line.size() && page > 0 ? page : 0;
}

std::string_view last_title(std::string_view title) {
    const std::size_t at = title.rfind(" > ");
    return at == std::string_view::npos ? title : title.substr(at + 3);
}

std::string passage_for_network(const Bundle& bundle, const Passage& p) {
    std::string out(last_title(bundle.sections[p.section].title));
    out += ". ";
    if (!p.head.empty()) {
        out += p.head;
        out += ' ';
    }
    return out + p.text;
}

}  // namespace htpd
