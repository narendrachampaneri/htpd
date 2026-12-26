#include "htpd/markdown_writer.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <system_error>
#include <utility>

#include "htpd/contents.hpp"
#include "htpd/text.hpp"

namespace htpd {

namespace fs = std::filesystem;

namespace {

constexpr int kDeepestHeading = 6;   // Markdown has no more levels
// This stands in the second block of every file of this form, and tells it from the files of others.
constexpr std::string_view kMadeBy = "made by HTPD. [p N] marks the start of page N.";

constexpr bool is_digit(char c) { return c >= '0' && c <= '9'; }

// ---- pages ------------------------------------------------------------------

// "[p 12]", or "[p 12, OCR]" for a page with words read from pictures. `page` counts from 0.
std::string page_mark(int page, bool ocr) { return std::format("[p {}{}]", page + 1, ocr ? ", OCR" : ""); }

// True for text of the PDF that begins like a page mark of this file.
bool looks_like_page_mark(std::string_view s) {
    if (!s.starts_with("[p ")) return false;
    std::size_t i = 3;
    while (i < s.size() && is_digit(s[i])) ++i;
    return i > 3 && (s.substr(i).starts_with("]") || s.substr(i).starts_with(", OCR]"));
}

// "2, 14-16": 0-based pages in order, written from 1. A very long list is cut.
std::string page_ranges(std::span<const int> pages) {
    constexpr std::size_t kMostRanges = 30;
    std::string out;
    std::size_t ranges = 0;
    for (std::size_t i = 0; i < pages.size();) {
        std::size_t last = i;
        while (last + 1 < pages.size() && pages[last + 1] == pages[last] + 1) ++last;
        if (++ranges > kMostRanges) return out + std::format(" and {} more", pages.size() - i);
        if (!out.empty()) out += ", ";
        out += last == i ? std::format("{}", pages[i] + 1) : std::format("{}-{}", pages[i] + 1, pages[last] + 1);
        i = last + 1;
    }
    return out;
}

// ---- headings ---------------------------------------------------------------

// The heading that a section has in the document; "" for a section that the converter made itself: the text
// before the first heading, a page of a document without headings, a part of a long text ("2 Registers - pages
// 4-5"). The topics that the running header gives such a part stand nowhere else in the text, so they are kept.
std::string_view printed_heading(const Section& s, const std::vector<Section>& sections) {
    if (s.source == HeadingSource::None) return {};
    if (s.source != HeadingSource::Pages) return s.title;
    const std::string_view title = s.title;
    const std::size_t from = s.parent && title.starts_with(sections[*s.parent].title) ? sections[*s.parent].title.size() : 0;
    std::size_t at = title.find(" - page", from);
    if (at == std::string_view::npos) return {};
    at = title.find_first_not_of("s 0123456789-", at + std::string_view(" - page").size());
    return at != std::string_view::npos && title.substr(at).starts_with(": ") ? title.substr(at + 2) : std::string_view{};
}

// ---- lists ------------------------------------------------------------------

// Signs that begin an item of a list. The weak ones are often something else - the dash before the name of an
// author, a square before a title, a sign of multiplication - and count only next to another item with the same sign.
struct Bullet {
    std::string_view sign;
    bool weak;
};
constexpr Bullet kBullets[] = {
    {"\u2022", false}, {"\u25E6", false}, {"\u25AA", false}, {"\u2023", false}, {"\u25CF", false}, {"\u25CB", false},
    {"-", false},      {"\u2013", true},  {"\u2014", true},  {"\u00B7", true},  {"\u25A0", true},
};

// The bullet at the start of a paragraph ("" when there is none).
std::string_view bullet_at(std::span<const Paragraph> paragraphs, std::size_t i) {
    const auto starts_with_sign = [&](std::size_t k, std::string_view sign) {
        if (k >= paragraphs.size() || paragraphs[k].kind != ParagraphKind::Text) return false;
        const std::string& t = paragraphs[k].text;
        return t.size() > sign.size() + 1 && t.starts_with(sign) && t[sign.size()] == ' ';
    };
    for (const Bullet& b : kBullets) {
        if (!starts_with_sign(i, b.sign)) continue;
        return !b.weak || starts_with_sign(i + 1, b.sign) || (i > 0 && starts_with_sign(i - 1, b.sign)) ? b.sign : std::string_view{};
    }
    return {};
}

// The bytes of the number of a list item with the blank behind it ("12. ", "3) "), or 0.
std::size_t item_number(std::string_view s) {
    std::size_t i = 0;
    while (i < s.size() && i < 3 && is_digit(s[i])) ++i;
    return i > 0 && i + 1 < s.size() && (s[i] == '.' || s[i] == ')') && s[i + 1] == ' ' ? i + 2 : 0;
}

// ---- tables -----------------------------------------------------------------

struct Row {
    std::vector<std::string_view> cells;
    std::optional<int> new_page;   // the page that starts with this row, inside a table over a page break

    bool empty() const {
        return std::ranges::all_of(cells, [](std::string_view c) { return c.empty(); });
    }
};

std::string_view trimmed(std::string_view s) {
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
    return s;
}

// The cells of a row of the model: " | " between two cells. An empty cell at an end of the row may have lost its
// blank there ("| b", "a |").
std::vector<std::string_view> cells_of(std::string_view row) {
    std::vector<std::string_view> cells;
    if (row.starts_with("| ")) {
        cells.emplace_back();
        row.remove_prefix(2);
    }
    for (std::size_t bar; (bar = row.find(" | ")) != std::string_view::npos; row.remove_prefix(bar + 3)) {
        cells.push_back(trimmed(row.substr(0, bar)));
    }
    if (row.ends_with(" |")) {
        cells.push_back(trimmed(row.substr(0, row.size() - 2)));
        row = {};
    }
    cells.push_back(trimmed(row));
    return cells;
}

// The rows of a table that hold any text.
std::vector<Row> rows_of(const Paragraph& p) {
    std::vector<Row> rows;
    std::optional<int> new_page;
    auto next = p.page_starts.begin();
    const std::string_view text = p.text;
    for (std::size_t from = 0; from < text.size();) {
        const std::size_t end = std::min(text.find('\n', from), text.size());
        while (next != p.page_starts.end() && next->first <= from) new_page = (next++)->second;
        Row row{cells_of(text.substr(from, end - from)), new_page};
        if (!row.empty()) {
            rows.push_back(std::move(row));
            new_page.reset();
        }
        from = end + 1;
    }
    return rows;
}

// True when a line that starts with this cell would start another block of Markdown and end the table: a heading,
// a quotation, a list item, a listing, a rule, HTML.
bool breaks_table(std::string_view cell) {
    if (cell.empty()) return false;
    if (text::md_paragraph(cell).size() != cell.size()) return true;
    std::size_t sign = 0;   // the bytes of a list sign: "-", "+", "*", "12.", "3)"
    if (cell.front() == '-' || cell.front() == '+' || cell.front() == '*') {
        sign = 1;
    } else {
        while (sign < cell.size() && sign < 9 && is_digit(cell[sign])) ++sign;
        if (sign == 0 || sign == cell.size() || (cell[sign] != '.' && cell[sign] != ')')) return false;
        ++sign;
    }
    return sign == cell.size() || cell[sign] == ' ';
}

// A cell of a Markdown table: a bar inside it gets a backslash, and so does every backslash right before the bar.
void append_cell(std::string& out, std::string_view cell) {
    for (std::size_t i = 0; i < cell.size(); ++i) {
        if (cell[i] == '|') {
            for (std::size_t k = i; k > 0 && cell[k - 1] == '\\'; --k) out.push_back('\\');
            out.push_back('\\');
        }
        out.push_back(cell[i]);
    }
}

// ---- the file ---------------------------------------------------------------

// Pages of the PDF without a line of text (from 0).
std::vector<int> pages_without_text(const std::vector<Section>& sections, int page_count) {
    std::vector<bool> has_text(static_cast<std::size_t>(std::max(page_count, 0)), false);
    const auto seen = [&](int page) {
        if (page >= 0 && static_cast<std::size_t>(page) < has_text.size()) has_text[static_cast<std::size_t>(page)] = true;
    };
    for (const Section& s : sections) {
        if (!printed_heading(s, sections).empty()) seen(s.page_start);
        for (const Paragraph& p : s.paragraphs) {
            if (p.kind == ParagraphKind::Figure) continue;
            seen(p.page);
            for (const auto& [at, page] : p.page_starts) seen(page);
        }
    }
    std::vector<int> out;
    for (std::size_t p = 0; p < has_text.size(); ++p) {
        if (!has_text[p]) out.push_back(static_cast<int>(p));
    }
    return out;
}

class Writer {
public:
    Writer(const std::vector<Section>& sections, const BundleInfo& info, std::string_view figures, std::vector<int> empty_pages)
        : sections_(sections), info_(info), figures_(figures), empty_pages_(std::move(empty_pages)) {
        for (const Section& s : sections) ocr_pages_.insert(ocr_pages_.end(), s.ocr_pages.begin(), s.ocr_pages.end());
        std::ranges::sort(ocr_pages_);
        ocr_pages_.erase(std::unique(ocr_pages_.begin(), ocr_pages_.end()), ocr_pages_.end());
        collect_words_near_figures();
    }

    std::string text() {
        const std::string title = text::collapse_spaces(document_title(info_));
        std::string file = info_.source_file;
        std::ranges::replace(file, '"', '\'');
        out_ = std::format("# {}\n\nText of \"{}\" ({} page{}), {} Give the page of every fact. If the answer is not in "
                           "this text, say so.",
                           title, file, info_.meta.page_count, info_.meta.page_count == 1 ? "" : "s", kMadeBy);
        last_ = Block::Other;
        bool first_heading = true;
        for (const Section& s : sections_) {
            const std::string_view heading = printed_heading(s, sections_);
            if (!heading.empty()) {
                // The title of the document stands at the top of the file already.
                const bool is_title = first_heading && text::skeleton(heading) == text::skeleton(title);
                first_heading = false;
                if (!is_title) write_heading(s.level, heading, s.page_start);
            }
            write_paragraphs(s, heading);
        }
        write_end();
        out_.push_back('\n');
        return std::move(out_);
    }

private:
    enum class Block { Heading, Bullet, Number, Other };

    // What stands between the last block and the next one: a line break after a heading and between two items of a
    // list, else an empty line.
    void begin(Block next) {
        const bool list_goes_on = (next == Block::Bullet || next == Block::Number) && next == last_;
        const bool under_heading = last_ == Block::Heading && next != Block::Heading;
        out_ += list_goes_on || under_heading ? "\n" : "\n\n";
        last_ = next;
    }

    // The mark of a page that starts here, with a blank behind it; "" when the text is on that page already.
    std::string start_page(int page) {
        if (page == page_) return {};
        page_ = page;
        return page_mark(page, std::ranges::binary_search(ocr_pages_, page)) + " ";
    }

    // The same on a line of its own, before a heading or a listing.
    void start_page_line(int page) {
        std::string mark = start_page(page);
        if (mark.empty()) return;
        mark.back() = '\n';
        out_ += mark;
    }

    void write_heading(int level, std::string_view title, int page) {
        begin(Block::Heading);
        if (page > page_) start_page_line(page);
        out_.append(static_cast<std::size_t>(std::clamp(level, 1, kDeepestHeading)), '#');
        out_ += ' ';
        out_ += title;
    }

    void write_paragraphs(const Section& s, std::string_view heading) {
        signs_.clear();
        item_before_ = false;
        const std::span<const Paragraph> all = s.paragraphs;
        for (std::size_t i = 0; i < all.size(); ++i) {
            const Paragraph& p = all[i];
            switch (p.kind) {
                case ParagraphKind::Text:
                    // A title that the page shows as text, too (over several lines, for example): it stands right above.
                    if (i == 0 && !heading.empty() && text::skeleton(p.text) == text::skeleton(heading)) break;
                    write_text(p, bullet_at(all, i));
                    break;
                case ParagraphKind::Rows:
                    write_rows(p);
                    break;
                case ParagraphKind::Code:
                    write_block(p.page, p.text);
                    break;
                case ParagraphKind::Figure:
                    write_figure(p);
                    break;
                case ParagraphKind::Note:
                    begin(Block::Other);
                    out_ += start_page(p.page);
                    out_ += p.text;
                    break;
            }
            if (p.kind != ParagraphKind::Text) item_before_ = false;
        }
    }

    // How deep an item stands: a sign seen before in this list has its depth; a new sign right after an item is one
    // level deeper; a new sign after other text starts a new list.
    std::size_t depth_of(std::string_view sign) {
        const auto known = std::ranges::find(signs_, sign);
        if (known != signs_.end()) {
            signs_.erase(known + 1, signs_.end());
        } else {
            if (!item_before_) signs_.clear();
            signs_.push_back(sign);
        }
        return signs_.size() - 1;
    }

    void write_text(const Paragraph& p, std::string_view bullet) {
        std::string_view text = p.text;
        std::size_t sign_bytes = 0;
        if (!bullet.empty()) {
            const std::size_t depth = depth_of(bullet);
            begin(Block::Bullet);
            out_.append(2 * depth, ' ');
            out_ += "- ";
            sign_bytes = bullet.size() + 1;
        } else if (const std::size_t number = item_number(text); number > 0) {
            begin(Block::Number);
            out_ += text.substr(0, number);
            sign_bytes = number;
        } else {
            begin(Block::Other);
        }
        item_before_ = !bullet.empty();

        // The text, cut where a new page begins in it: that page starts a line.
        std::size_t from = sign_bytes;
        std::string mark = start_page(p.page);
        for (const auto& [at, page] : p.page_starts) {
            if (at <= from || at >= text.size()) continue;
            append_line(mark, trimmed(text.substr(from, at - from)));
            mark = start_page(page);
            out_ += mark.empty() ? ' ' : '\n';
            from = at;
        }
        append_line(mark, text.substr(from));
    }

    // Text behind the mark of its page; without a mark it starts a line, and must not look like structure there.
    void append_line(std::string_view mark, std::string_view text) {
        if (!mark.empty()) {
            out_ += mark;
            out_ += text;
        } else {
            out_ += looks_like_page_mark(text) ? '\\' + std::string(text) : text::md_paragraph(text);
        }
    }

    // Literal lines between two fences.
    void write_block(int page, std::string_view text) {
        begin(Block::Other);
        start_page_line(page);
        const std::string fence = text::md_fence(text);
        out_ += std::format("{}\n{}\n{}", fence, text, fence);
    }

    void write_rows(const Paragraph& p) {
        const std::vector<Row> rows = rows_of(p);
        const bool sure = std::ranges::all_of(rows, [&](const Row& r) { return r.cells.size() == rows.front().cells.size(); });
        if (sure) {
            write_table(p.page, rows);
            return;
        }
        // Not one table for certain: the rows of each page for themselves.
        int page = p.page;
        for (std::size_t first = 0; first < rows.size();) {
            page = rows[first].new_page.value_or(page);
            std::size_t end = first + 1;
            while (end < rows.size() && !rows[end].new_page) ++end;
            write_page_rows(page, std::span(rows).subspan(first, end - first));
            first = end;
        }
    }

    void write_page_rows(int page, std::span<const Row> rows) {
        const std::size_t columns = rows.front().cells.size();
        if (std::ranges::all_of(rows, [&](const Row& r) { return r.cells.size() == columns; })) {
            write_table(page, rows);
            return;
        }
        // The converter was not sure of the columns. A Markdown table gives every cell the name above it, and here
        // it could be the wrong one: the lines are written as they stand.
        std::string lines;
        for (const Row& row : rows) {
            if (!lines.empty()) lines.push_back('\n');
            lines += plain_row(row);
        }
        write_block(page, lines);
    }

    static std::string plain_row(const Row& row) {
        std::string out;
        for (std::size_t c = 0; c < row.cells.size(); ++c) {
            if (c > 0) out += c == 1 && row.cells[0].empty() ? "|" : " |";
            if (!row.cells[c].empty()) {
                if (c > 0) out += ' ';
                out += row.cells[c];
            }
        }
        return out;
    }

    void write_table(int page, std::span<const Row> rows) {
        if (rows.empty()) return;
        begin(Block::Other);
        const std::size_t columns = rows.front().cells.size();
        if (rows.size() == 1 || columns < 2) {   // no names over the cells, or no cells: lines
            for (const Row& row : rows) {
                if (&row != &rows.front()) begin(Block::Other);
                append_line(start_page(row.new_page.value_or(page)), plain_row(row));
            }
            return;
        }
        append_table_row(rows.front(), start_page(page), columns);
        out_ += "\n-";
        for (std::size_t c = 1; c < columns; ++c) out_ += "|-";
        std::string mark;
        for (const Row& row : rows.subspan(1)) {
            if (row.new_page) mark = start_page(*row.new_page);
            if (row.new_page && row.cells == rows.front().cells) continue;   // the head, printed again on the new page
            out_ += '\n';
            append_table_row(row, mark, 0);
            mark.clear();
        }
    }

    // One line of a Markdown table, with a bar only between two cells. The page mark is part of the first cell.
    // `least`: the number of cells the row must have; Markdown adds the ones that are missing in any other row.
    void append_table_row(const Row& row, std::string_view mark, std::size_t least) {
        std::size_t cells = row.cells.size();
        while (cells > least && cells > 1 && row.cells[cells - 1].empty()) --cells;
        std::string first(mark);
        append_cell(first, row.cells.front());
        if (!first.empty() && first.back() == ' ') first.pop_back();   // a mark in an empty cell
        if (mark.empty() && (first.empty() || breaks_table(row.cells.front()))) {
            out_ += '|';
            if (!first.empty()) out_ += ' ';
        }
        out_ += first;
        for (std::size_t c = 1; c < cells; ++c) {
            out_ += " |";
            if (row.cells[c].empty()) continue;
            out_ += ' ';
            append_cell(out_, row.cells[c]);
        }
        if (cells > 1 && row.cells[cells - 1].empty()) out_ += " |";   // a bar at the end of a line closes the last cell
    }

    // The caption of a figure is a line of its page in almost every document, and stands there in the text. From
    // the tags of a PDF it may be a description that no page shows.
    void collect_words_near_figures() {
        for (const FigureFile& f : info_.figures) {
            if (!f.caption.empty()) words_.try_emplace(f.page);
        }
        if (words_.empty()) return;
        const auto add = [&](int page, std::string_view text) {
            if (const auto it = words_.find(page); it != words_.end()) it->second += text::skeleton(text);
        };
        for (const Section& s : sections_) {
            add(s.page_start, printed_heading(s, sections_));
            for (const Paragraph& p : s.paragraphs) {
                if (p.kind == ParagraphKind::Figure) continue;
                add(p.page, p.text);
                for (const auto& [at, page] : p.page_starts) add(page, p.text);
            }
        }
    }

    void write_figure(const Paragraph& p) {
        int id = 0;
        std::from_chars(p.text.data(), p.text.data() + p.text.size(), id);
        if (id < 1 || static_cast<std::size_t>(id) > info_.figures.size()) return;
        const FigureFile& f = info_.figures[static_cast<std::size_t>(id) - 1];
        std::string name = std::format("F{}", id);
        if (!f.caption.empty() && !words_[f.page].contains(text::skeleton(f.caption))) name += ": " + text::md_link_text(f.caption);
        std::string target = std::format("{}/F{}.png", figures_, f.same_as != 0 ? f.same_as : id);
        if (target.find_first_of(" ()<>") != std::string::npos) {
            std::string safe = "<";
            for (const char c : target) {
                if (c == '<' || c == '>' || c == '\\') safe.push_back('\\');
                safe.push_back(c);
            }
            target = safe + ">";
        }
        begin(Block::Other);
        out_ += start_page(p.page);
        out_ += std::format("![{}]({})", name, target);
    }

    // One paragraph with what a reader of the text must know about it, and nothing when there is nothing to say.
    void write_end() {
        const auto count = [](std::size_t n, std::string_view what) { return std::format("{} {}{}", n, what, n == 1 ? "" : "s"); };
        std::vector<std::string> missing;
        std::string furniture;
        for (const FurniturePattern& p : info_.furniture.patterns) {
            // Not a page number alone, and not a header that changes with the chapter: its title is a heading.
            if (p.variants > 2 || text::letter_count(p.sample) < 4) continue;
            std::string sample = text::collapse_spaces(p.sample.substr(0, text::cut_at(p.sample, 120)));
            std::ranges::replace(sample, '"', '\'');
            furniture += std::format("{}\"{}\"", furniture.empty() ? "" : ", ", sample);
        }
        if (!furniture.empty()) missing.push_back(std::format("the header and footer of the pages ({})", furniture));
        if (info_.skipped_rotated > 0) missing.push_back(count(info_.skipped_rotated, "character") + " of rotated text");
        if (info_.unread > 0) missing.push_back(count(info_.unread, "character") + " without a code in the PDF");
        if (info_.ocr.words_dropped > 0) missing.push_back(count(info_.ocr.words_dropped, "word") + " OCR was not sure of");

        std::vector<std::string> notes;
        if (!missing.empty()) {
            std::string list;
            for (const std::string& m : missing) list += (list.empty() ? "" : "; ") + m;
            notes.push_back(std::format("Not in this text: {}.", list));
        }
        if (!empty_pages_.empty()) {
            notes.push_back(std::format("Page{} without text: {}.", empty_pages_.size() == 1 ? "" : "s", page_ranges(empty_pages_)));
        }
        if (!ocr_pages_.empty()) notes.push_back("Pages marked OCR hold words read from pictures: some may be misread.");
        if (info_.unmapped > 0) {
            notes.push_back(std::format("{} may be wrong: the PDF does not say what {}.", count(info_.unmapped, "character"),
                                        info_.unmapped == 1 ? "it means" : "they mean"));
        }
        if (notes.empty()) return;
        begin(Block::Other);
        out_ += '[';
        for (std::size_t i = 0; i < notes.size(); ++i) out_ += (i > 0 ? " " : "") + notes[i];
        out_ += ']';
    }

    const std::vector<Section>& sections_;
    const BundleInfo& info_;
    std::string_view figures_;
    std::vector<int> empty_pages_;        // the pages without text, in order
    std::vector<int> ocr_pages_;          // in order
    std::map<int, std::string> words_;    // of the pages that have figures with a caption
    std::string out_;
    Block last_ = Block::Other;
    int page_ = -1;                       // the page of the last mark
    std::vector<std::string_view> signs_; // the bullets of the list so far, from the outermost
    bool item_before_ = false;            // the last block was an item with a bullet
};

// True for a file of this form: a title, and the paragraph that says what the file is.
bool is_markdown_form(const fs::path& file) {
    constexpr std::size_t kEnough = 16 * 1024;   // for the longest title
    std::ifstream in(file, std::ios::binary);
    std::string head(kEnough, '\0');
    in.read(head.data(), static_cast<std::streamsize>(head.size()));
    head.resize(static_cast<std::size_t>(in.gcount()));
    const std::size_t second = head.find("\n\n");
    if (!head.starts_with("# ") || second == std::string::npos) return false;
    const std::string_view block = std::string_view(head).substr(second + 2, head.find("\n\n", second + 2) - second - 2);
    return block.starts_with("Text of \"") && block.contains(kMadeBy);
}

// The pictures "F<n>.png" in a folder: those of a conversion before.
std::set<fs::path> pictures_in(const fs::path& folder) {
    std::set<fs::path> out;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (name.starts_with("F") && name.ends_with(".png") && text::is_all_digits(std::string_view(name).substr(1, name.size() - 5))) {
            out.insert(it->path());
        }
    }
    return out;
}

}  // namespace

Result<WriteReport> write_markdown_file(const fs::path& file, const std::vector<Section>& sections, const BundleInfo& info,
                                        const WriteOptions& options) {
    std::error_code ec;
    const bool there = fs::exists(file, ec);
    if (there) {
        if (fs::is_directory(file, ec)) {
            return fail(std::format("'{}' is a folder; give a file name for the Markdown file", file.string()));
        }
        if (!is_markdown_form(file)) {
            return fail(std::format("'{}' exists and is not a Markdown file made by HTPD; it was left alone", file.string()));
        }
        if (!options.force) return fail(std::format("'{}' exists; use --force to replace it", file.string()));
    }
    const std::string folder_name = file.stem().string() + "_figures";
    const fs::path folder = file.parent_path() / folder_name;
    std::set<fs::path> old = pictures_in(folder);
    if (!info.figures.empty() && !old.empty() && !options.force) {
        return fail(std::format("'{}' holds pictures of figures; use --force to replace them", folder.string()));
    }
    if (!there && info.figures.empty()) old.clear();   // not of a file that is replaced here

    // The pictures first: when the text is there, everything it names is there.
    WriteReport report;
    for (const FigureFile& f : info.figures) {
        if (f.same_as != 0) continue;   // stored once, under the first figure with this picture
        const fs::path picture = folder / std::format("F{}.png", f.id);
        if (auto ok = write_whole_file(picture, f.png); !ok) return std::unexpected(ok.error());
        old.erase(picture);
        ++report.files;
        report.bytes += f.png.size();
    }
    const std::string content = markdown_text(sections, info, text::sanitize_utf8(folder_name));
    if (auto ok = write_whole_file(file, content); !ok) return std::unexpected(ok.error());
    ++report.files;
    report.bytes += content.size();
    for (const fs::path& picture : old) fs::remove(picture, ec);
    if (there && fs::is_empty(folder, ec) && !ec) fs::remove(folder, ec);
    return report;
}

std::string markdown_text(const std::vector<Section>& sections, const BundleInfo& info, std::string_view figures) {
    std::vector<Section> lean = sections;
    leave_out_printed_lists(lean);
    return Writer(lean, info, figures, pages_without_text(sections, info.meta.page_count)).text();
}

}  // namespace htpd
