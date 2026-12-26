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

bool ends_with_colon(std::string_view s) {   // spaces behind it do not count
    while (!s.empty()) {
        std::size_t at = s.size() - 1;
        while (at > 0 && (static_cast<unsigned char>(s[at]) & 0xC0) == 0x80) --at;
        std::size_t next = at;
        const char32_t c = text::decode_utf8(s, next);
        if (!unicode::is_space(c)) return c == U':';
        s = s.substr(0, at);
    }
    return false;
}

// The paragraphs of one section: they gather in one passage until it is full.
class Gatherer {
public:
    Gatherer(std::size_t section, std::size_t most, std::vector<Passage>& out) : section_(section), most_(most), out_(out) {}

    void add(std::string_view text, std::size_t block, int page) {
        const std::size_t n = count_tokens(text);
        const bool keeps_it = announces_ && passage_.tokens * 10 < most_ * 6;   // "The steps are:" and then the first step
        if (open_ && passage_.tokens + n > most_ && !keeps_it) close();
        if (open_) {
            passage_.text += '\n';
        } else {
            passage_ = {.section = section_, .block = block, .page = page, .head = {}, .text = {}};
            open_ = true;
        }
        passage_.text += text;
        passage_.tokens += n;
        passage_.last_block = block;
        passage_.last_page = page;
        announces_ = ends_with_colon(text);
    }

    void close() {
        if (open_) out_.push_back(std::move(passage_));
        open_ = announces_ = false;
    }

private:
    std::size_t section_, most_;
    std::vector<Passage>& out_;
    Passage passage_;
    bool open_ = false, announces_ = false;
};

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
    // Puts parts together, with `between` them, as long as they fit; take(text, tokens, first part, end of the parts).
    const auto fill = [most](const std::vector<std::string_view>& parts, char between, const auto& take) {
        std::string text;
        std::size_t tokens = 0, first = 0;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            const std::size_t n = count_tokens(parts[i]);
            if (i > first && tokens + n > most) {
                take(std::move(text), tokens, first, i);
                text.clear();
                tokens = 0;
                first = i;
            }
            if (i > first) text += between;
            text += parts[i];
            tokens += n;
        }
        take(std::move(text), tokens, first, parts.size());
    };
    for (std::size_t s = 0; s < bundle.sections.size(); ++s) {
        const std::vector<BundleBlock>& blocks = bundle.sections[s].blocks;
        Gatherer gatherer(s, most, out);
        for (std::size_t b = 0; b < blocks.size(); ++b) {
            const BundleBlock& block = blocks[b];
            if (block.kind == BundleBlock::Kind::Paragraph) {
                if (count_tokens(block.text) <= most) gatherer.add(block.text, b, block.page);
                else fill(sentences(block.text), ' ', [&](const std::string& text, std::size_t, std::size_t, std::size_t) { gatherer.add(text, b, block.page); });
                continue;
            }
            gatherer.close();
            std::vector<std::string_view> rows = lines_of(block.text);
            std::string_view head;
            if (block.text.contains('|')) {   // rows of cells: the first one names the columns
                head = rows.front();
                if (rows.size() > 1) rows.erase(rows.begin());
            }
            int page = block.page;
            fill(rows, '\n', [&](std::string text, std::size_t tokens, std::size_t first, std::size_t end) {
                Passage p{.section = s, .block = b, .last_block = b, .page = page, .kind = block.kind, .first = first == 0,
                          .head = std::string(head), .text = std::move(text), .tokens = tokens};
                for (std::size_t i = first; i < end; ++i) {
                    if (const int mark = page_mark(rows[i]); mark > 0) page = mark;
                }
                p.last_page = page;
                out.push_back(std::move(p));
            });
        }
        gatherer.close();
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
