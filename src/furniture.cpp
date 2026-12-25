#include "htpd/furniture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>
#include <utility>

#include "htpd/text.hpp"

namespace htpd {

namespace {

// Baselines closer than this (in points) belong to the same slot.
constexpr float kSlotTolerance = 2.0f;
// A slot must be present on this share of the pages that have text.
constexpr double kMinCoverage = 0.4;
// A slot found on right pages only (or on left pages only) belongs to those: it must be present on
// this share of them, and on this many.
constexpr double kMinCoverageOneSide = 0.6;
constexpr std::size_t kMinPagesOneSide = 4;
// Share of a slot's pages that must show a repeating text ...
constexpr double kMinRepeated = 0.6;
// ... or share the same first or last two words.
constexpr double kMinSameAffix = 0.8;
// Share of a slot's pages on which only furniture lies further out.
constexpr double kMinAttached = 0.8;
// A running header is set apart from the text body. A line whose baseline is
// closer than this many of its font sizes to the next line of the body (further in)
// belongs to the body: a heading or the header row of a table that starts
// right below the running header ("Register 30.2.43: ...", "2.1 Summary").
constexpr float kGluedToBody = 2.5f;
// A line with the number of its page stays furniture, however close, and so
// does a text on this share of the pages (the bar of a web page printed over the text) ...
constexpr double kEverywhere = 0.9;
// ... and the very same words on two thirds of many pages. On many pages at all they need less distance.
constexpr std::size_t kManyPages = 10;
constexpr float kSameWordsGlued = 1.8f;
// Further in than the band, words are looked for up to this share of the height.
constexpr double kFarBand = 0.18;

// "iv", "xii" ... page numbers of front matter.
bool is_roman_numeral(std::string_view s) {
    if (s.empty() || s.size() > 7) return false;
    return std::ranges::all_of(s, [](char c) {
        return c == 'i' || c == 'v' || c == 'x' || c == 'l' || c == 'c';
    });
}

// A candidate line: one that lies in the top or bottom band of its page.
struct BandLine {
    std::size_t page = 0;
    std::size_t index = 0;    // position in pages[page]
    bool top = true;
    float offset = 0;         // distance of the baseline from the page edge
    std::string key;          // furniture_key of the whole line
    std::string head;         // first two words of the key ("" if it has fewer)
    std::string tail;         // last two words of the key
    bool remove = false;
    std::size_t pattern = 0;  // the slot (index into the report's patterns) it is removed with
    bool page_number = false; // holds the number of its page (one that grows with the page)
    float set_apart = kGluedToBody;   // the distance to the body it needs, in font sizes: 0 when it stands everywhere
};

// The numbers written in a line (runs of up to five digits).
std::vector<long> numbers_in(std::string_view text) {
    std::vector<long> out;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] < '0' || text[i] > '9') {
            ++i;
            continue;
        }
        std::size_t j = i;
        long value = 0;
        while (j < text.size() && text[j] >= '0' && text[j] <= '9') value = value * 10 + (text[j++] - '0');
        if (j - i <= 5) out.push_back(value);
        i = j;
    }
    return out;
}

// The number at the start or the end of a line, where page numbers stand. `key` is the furniture_key of its text.
std::optional<long> number_at_the_edge(std::string_view key, std::string_view text) {
    const std::vector<long> numbers = numbers_in(text);
    if (numbers.empty()) return std::nullopt;
    if (key == "#" || key.starts_with("# ") || key.starts_with("page #")) return numbers.front();
    for (const std::string_view of : {"# of #", "#/#", "# / #", "# von #", "# de #"}) {   // "ACME Manual 3 of 20"
        if (numbers.size() > 1 && key.ends_with(of)) return numbers[numbers.size() - 2];
    }
    if (key.ends_with(" #")) return numbers.back();
    return std::nullopt;
}

// Whether a word of a key holds letters: a-z, or a character beyond ASCII that is no sign (U+0080 to U+00BF, U+2000 to U+2FFF).
bool has_letters(std::string_view word) {
    return std::ranges::any_of(word, [](char c) {
        const auto byte = static_cast<unsigned char>(c);
        return (c >= 'a' && c <= 'z') || (byte >= 0xC3 && byte != 0xE2);
    });
}

// Whether a key holds nothing but numbers and the words that belong to a page number: "#", "- # -", "page # of #".
bool is_bare_number(std::string_view key) {
    static constexpr std::array<std::string_view, 19> kOfPageNumbers = {
        "page", "pages", "p.", "pg", "pg.", "of", "de", "seite", "von", "página", "pág.", "pagina", "pag.", "di", "sur", "sida", "side", "strona", "страница"};
    for (std::size_t i = 0; i < key.size();) {
        const std::size_t end = std::min(key.find(' ', i), key.size());
        const std::string_view word = key.substr(i, end - i);
        if (has_letters(word) && std::ranges::find(kOfPageNumbers, word) == kOfPageNumbers.end()) return false;
        i = end + 1;
    }
    return key.contains('#');
}

// "question #", "figure #": one word and a number. It counts something else than pages.
bool is_word_and_number(std::string_view key) {
    if (is_bare_number(key) || !key.ends_with(" #")) return false;
    return std::ranges::all_of(key.substr(0, key.size() - 2), [](char c) { return has_letters({&c, 1}); });
}

// The cells (from, to) of the text at one height of a page.
std::vector<std::pair<float, float>> cells_at(const std::vector<Line>& page, float baseline) {
    std::vector<std::pair<float, float>> cells;
    for (const Line& line : page) {
        if (line.figure > 0 || line.text.empty() || std::fabs(line.baseline - baseline) > kSlotTolerance) continue;
        float from = line.x0;
        for (std::size_t k = 0; k < line.gap_begin.size() && k < line.gap_end.size(); ++k) {
            cells.emplace_back(from, line.gap_begin[k]);
            from = line.gap_end[k];
        }
        cells.emplace_back(from, line.x1);
    }
    std::ranges::sort(cells);
    return cells;
}

// The names of the columns above the first row of a table: two of them begin where cells of the row begin, or one inside
// the table stands over a cell of it.
bool heads_a_table(const std::vector<Line>& page, float head, float row) {
    const auto names = cells_at(page, head), cells = cells_at(page, row);
    std::size_t starts = 0;
    for (std::size_t i = 0; i < names.size(); ++i) {
        for (const auto& [from, to] : cells) {
            const float start = std::fabs(names[i].first - from), end = std::fabs(names[i].second - to);
            starts += start <= kSlotTolerance;
            if (i == 0 || i + 1 == names.size() || cells.size() < 2) continue;
            const float middle = std::fabs(names[i].first + names[i].second - from - to) / 2;
            if (std::min({start, end, middle}) <= kSlotTolerance) return true;
        }
    }
    return starts >= 2;
}

// Number of different pages on which each value occurs.
class PageCounter {
public:
    void add(const std::string& value, std::size_t page) {
        if (value.empty()) return;
        Entry& entry = counts_[value];
        if (entry.seen && entry.last_page == page) return;   // count a page once
        entry.seen = true;
        entry.last_page = page;
        ++entry.pages;
    }

    std::size_t pages(const std::string& value) const {
        const auto it = counts_.find(value);
        return it == counts_.end() ? 0 : it->second.pages;
    }

    // The value found on the most pages, and on how many.
    std::pair<std::string, std::size_t> most_common() const {
        std::pair<std::string, std::size_t> best{{}, 0};
        for (const auto& [value, entry] : counts_) {
            if (entry.pages > best.second || (entry.pages == best.second && value < best.first)) {
                best = {value, entry.pages};
            }
        }
        return best;
    }

private:
    struct Entry {
        std::size_t pages = 0;
        std::size_t last_page = 0;
        bool seen = false;
    };
    std::unordered_map<std::string, Entry> counts_;
};

void set_affixes(BandLine& line) {
    const std::string_view key = line.key;
    const std::size_t first_space = key.find(' ');
    if (first_space == std::string_view::npos) return;   // a single word has no affix
    const std::size_t second_space = key.find(' ', first_space + 1);
    line.head = std::string(key.substr(0, second_space));
    const std::size_t last_space = key.rfind(' ');
    const std::size_t before_last = last_space == 0 ? std::string_view::npos
                                                    : key.rfind(' ', last_space - 1);
    line.tail = std::string(before_last == std::string_view::npos ? key : key.substr(before_last + 1));
}


// ---- Chrome's print template -------------------------------------------------

bool digits_at(std::string_view s, std::size_t& i, std::size_t min_n, std::size_t max_n) {
    std::size_t n = 0;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9' && n < max_n) {
        ++i;
        ++n;
    }
    return n >= min_n;
}

bool char_at(std::string_view s, std::size_t& i, char c) {
    if (i < s.size() && s[i] == c) {
        ++i;
        return true;
    }
    return false;
}

// "10/24/26, 5:10 AM Title", "24.10.2026, 05:10 Title", "2026-10-24, 05:10 Title": the date and time
// Chrome puts above every page. Returns the length of the date and time, 0 when the line does not start so.
std::size_t chrome_date_time(std::string_view s) {
    std::size_t i = 0;
    if (!digits_at(s, i, 1, 4)) return 0;
    if (i >= s.size() || (s[i] != '/' && s[i] != '.' && s[i] != '-')) return 0;
    const char sep = s[i++];
    if (!digits_at(s, i, 1, 4) || !char_at(s, i, sep) || !digits_at(s, i, 1, 4)) return 0;
    if (!char_at(s, i, ',')) return 0;
    char_at(s, i, ' ');
    if (!digits_at(s, i, 1, 2) || !char_at(s, i, ':') || !digits_at(s, i, 2, 2)) return 0;
    if (char_at(s, i, ':')) digits_at(s, i, 2, 2);
    const std::size_t before_ampm = i;
    char_at(s, i, ' ');
    if (i + 1 < s.size() && (s[i] == 'A' || s[i] == 'P') && s[i + 1] == 'M') {
        i += 2;
    } else {
        i = before_ampm;
    }
    return i;
}

// "1/2" or "https://example.org/page 1/2": the address and page count Chrome puts below every page.
// Gives the page number n and the count N, 0 when the line is not such a footer.
bool chrome_counter(std::string_view s, long& n, long& total) {
    const std::size_t slash = s.rfind('/');
    if (slash == std::string_view::npos || slash + 1 >= s.size()) return false;
    std::size_t k = slash + 1;
    long b = 0;
    for (; k < s.size(); ++k) {
        if (s[k] < '0' || s[k] > '9' || b > 99999) return false;
        b = b * 10 + (s[k] - '0');
    }
    std::size_t start = slash;
    while (start > 0 && s[start - 1] >= '0' && s[start - 1] <= '9') --start;
    if (start == slash || slash - start > 5) return false;
    long a = 0;
    for (std::size_t m = start; m < slash; ++m) a = a * 10 + (s[m] - '0');
    const std::string_view before = s.substr(0, start);
    // Nothing before the count, or an address and a blank.
    if (!before.empty()) {
        if (before.back() != ' ') return false;
        const std::string_view address = before.substr(0, before.find(' '));
        if (!(address.starts_with("http://") || address.starts_with("https://") || address.starts_with("file://"))) {
            return false;
        }
    }
    n = a;
    total = b;
    return true;
}

// The topmost line of a page's top band and the lowest of its bottom band (index in the page, -1 when none).
struct EdgeLines {
    int top = -1, bottom = -1;
};

EdgeLines edge_lines(const std::vector<Line>& page, float height, double band) {
    EdgeLines edge;
    float top_y = 1e9f, bottom_y = -1e9f;
    for (std::size_t i = 0; i < page.size(); ++i) {
        const Line& l = page[i];
        if (l.figure > 0 || l.text.empty()) continue;
        const double centre = (l.y0 + l.y1) / 2.0;
        if (centre < band * height && l.baseline < top_y) {
            top_y = l.baseline;
            edge.top = static_cast<int>(i);
        }
        if (centre > (1.0 - band) * height && l.baseline > bottom_y) {
            bottom_y = l.baseline;
            edge.bottom = static_cast<int>(i);
        }
    }
    return edge;
}

// Chrome's header and footer: taken out when they stand on every page exactly as Chrome writes
// them (the same date and time above; below, the page n of N for every page). Adds a pattern to the
// report for the header and one for the footer, and removes the lines from the pages.
void remove_chrome_template(std::vector<std::vector<Line>>& pages, std::span<const float> heights, double band,
                            FurnitureReport& report) {
    std::vector<EdgeLines> edges(pages.size());
    bool header = true, footer = true;
    std::string date;
    for (std::size_t p = 0; p < pages.size(); ++p) {
        const float height = p < heights.size() ? heights[p] : 0.0f;
        if (height <= 0) return;
        edges[p] = edge_lines(pages[p], height, band);
        if (edges[p].top < 0) {
            header = false;
        } else {
            const std::string_view text = pages[p][static_cast<std::size_t>(edges[p].top)].text;
            const std::size_t n = chrome_date_time(text);
            if (n == 0 || (!date.empty() && text.substr(0, n) != date)) header = false;
            else if (date.empty()) date = std::string(text.substr(0, n));
        }
        long n = 0, total = 0;
        if (edges[p].bottom < 0 || !chrome_counter(pages[p][static_cast<std::size_t>(edges[p].bottom)].text, n, total) ||
            n != static_cast<long>(p) + 1 || total != static_cast<long>(pages.size())) {
            footer = false;
        }
    }
    for (const bool top : {true, false}) {
        if (top ? !header : !footer) continue;
        FurniturePattern pattern;
        pattern.top = top;
        pattern.pages = pages.size();
        pattern.page_text.resize(pages.size());
        std::vector<std::string> keys;
        for (std::size_t p = 0; p < pages.size(); ++p) {
            const int at = top ? edges[p].top : edges[p].bottom;
            const std::string& text = pages[p][static_cast<std::size_t>(at)].text;
            if (pattern.sample.empty()) pattern.sample = text;
            pattern.page_text[p] = text;
            keys.push_back(furniture_key(text));
        }
        std::ranges::sort(keys);
        pattern.variants = static_cast<std::size_t>(std::unique(keys.begin(), keys.end()) - keys.begin());
        report.removed_lines += pages.size();
        report.patterns.push_back(std::move(pattern));
        // Remove: the indices are those of the page as it was, so the footer goes first when both are removed.
    }
    for (std::size_t p = 0; p < pages.size(); ++p) {
        std::vector<int> gone;
        if (header) gone.push_back(edges[p].top);
        if (footer) gone.push_back(edges[p].bottom);
        std::ranges::sort(gone, std::greater{});
        for (const int at : gone) pages[p].erase(pages[p].begin() + at);
    }
}

}  // namespace

std::string furniture_key(std::string_view text) {
    std::string key;
    bool in_digits = false;
    for (char c : text::to_lower_ascii(text::collapse_spaces(text))) {
        if (c >= '0' && c <= '9') {
            if (!in_digits) key.push_back('#');
            in_digits = true;
        } else {
            in_digits = false;
            key.push_back(c);
        }
    }
    if (is_roman_numeral(key)) key = "#";
    return key;
}

// A marked line glued to the text body is content: puts it back. From the body
// outwards, so that a heading above a table header row that is put back is put
// back too.
static void put_back_glued(const std::vector<std::vector<Line>>& pages, std::vector<BandLine>& band) {
    std::vector<std::vector<BandLine*>> by_page(pages.size());
    for (BandLine& line : band) {
        if (line.remove) by_page[line.page].push_back(&line);
    }
    for (std::size_t p = 0; p < by_page.size(); ++p) {
        if (by_page[p].empty()) continue;
        std::vector<bool> removed(pages[p].size(), false);
        for (const BandLine* line : by_page[p]) removed[line->index] = true;
        std::ranges::sort(by_page[p], [](const BandLine* a, const BandLine* b) {   // innermost first
            if (a->top != b->top) return a->top;
            return a->offset > b->offset;
        });
        for (BandLine* line : by_page[p]) {
            if (line->page_number) continue;   // never text of the body
            const Line& l = pages[p][line->index];
            float nearest = -1;
            for (std::size_t i = 0; i < pages[p].size(); ++i) {
                const Line& other = pages[p][i];
                if (removed[i] || other.figure > 0 || other.text.empty()) continue;
                const float distance = line->top ? other.baseline - l.baseline : l.baseline - other.baseline;
                if (distance <= kSlotTolerance) continue;   // the same slot, or further out
                if (nearest < 0 || distance < nearest) nearest = distance;
            }
            if (nearest > 0 && nearest < line->set_apart * l.size) {
                line->remove = false;
                removed[line->index] = false;
            }
        }
    }
}

// ---- Furniture further in than the band ----------------------------------------

namespace {

// Where the margins are wide, the number of the page and the running header stand further in than the band (the standard
// LaTeX classes print them at 11 to 13 % of the height), and a page that lies on its side has them at another place than the
// others. Only the outermost row of a page that is not taken out yet can be one, on a page with other text: all the text at
// one height, so that a label is judged together with its value.
class FarRows {
public:
    FarRows(const std::vector<std::vector<Line>>& pages, std::span<const float> heights, std::size_t text_pages, std::vector<BandLine>& band,
            FurnitureReport& report)
        : pages_(pages), heights_(heights), text_pages_(text_pages), band_(band), report_(report), in_band_(pages.size()) {
        for (std::size_t k = 0; k < band.size(); ++k) in_band_[band[k].page].emplace(band[k].index, k);
        std::vector<float> sizes;
        for (const auto& page : pages) {
            for (const Line& line : page) sizes.push_back(line.size);
        }
        if (!sizes.empty()) body_size_ = middle_of(sizes);
    }

    // Marks what it finds at the top or at the bottom of the pages: up to four rows, one after the other.
    void mark(bool top) {
        for (int row = 0; row < 4; ++row) {
            find_outermost(top);
            found_.clear();
            taken_.clear();
            find_growing_numbers();
            find_same_words(top);
            find_known(top);
            if (found_.empty()) return;
            mark_found(top);
        }
    }

private:
    struct Row {
        std::size_t page = 0;
        std::vector<std::size_t> lines;   // positions in the page, from left to right
        float offset = 0;                 // distance of the baseline from the page edge
        float size = 0;                   // of its largest letters
        std::string text, key;
        std::string first, last;          // its first and its last cell; empty when it has only one
    };
    using Rows = std::vector<const Row*>;
    struct Found {
        Rows rows;
        bool number = false;                  // the numbers of the pages
        std::optional<std::size_t> pattern;   // the one of the other pages; none: a new one
    };

    static float middle_of(std::vector<float>& values) {
        const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
        std::ranges::nth_element(values, middle);
        return *middle;
    }

    void find_outermost(bool top) {
        outer_.clear();
        for (std::size_t p = 0; p < pages_.size() && p < heights_.size(); ++p) {
            const auto from_edge = [&](std::size_t i) { return top ? pages_[p][i].baseline : heights_[p] - pages_[p][i].baseline; };
            Row row;
            row.page = p;
            row.offset = std::numeric_limits<float>::max();
            float innermost = 0;
            std::vector<std::size_t> texts;
            for (std::size_t i = 0; i < pages_[p].size(); ++i) {
                const auto it = in_band_[p].find(i);
                if (pages_[p][i].figure > 0 || pages_[p][i].text.empty() || (it != in_band_[p].end() && band_[it->second].remove)) continue;
                texts.push_back(i);
                row.offset = std::min(row.offset, from_edge(i));
                innermost = std::max(innermost, from_edge(i));
            }
            if (innermost <= row.offset + kSlotTolerance) continue;   // the only text of its page
            std::ranges::copy_if(texts, std::back_inserter(row.lines), [&](std::size_t i) { return from_edge(i) <= row.offset + kSlotTolerance; });
            std::ranges::sort(row.lines, {}, [&](std::size_t i) { return pages_[p][i].x0; });
            for (const std::size_t i : row.lines) {
                const Line& line = pages_[p][i];
                row.text += (row.text.empty() ? "" : " ") + line.text;
                row.size = std::max(row.size, line.size);
            }
            const Line &left = pages_[p][row.lines.front()], &right = pages_[p][row.lines.back()];
            if (row.lines.size() > 1 || !left.gaps.empty()) {
                row.first = left.gaps.empty() ? left.text : left.text.substr(0, left.gaps.front());
                row.last = right.gaps.empty() ? right.text : right.text.substr(right.gaps.back() + 1);
            }
            row.key = furniture_key(row.text);
            outer_.push_back(std::move(row));
        }
    }

    Rows at_one_place(Rows rows) const {
        if (rows.empty()) return rows;
        std::vector<float> offsets;
        for (const Row* r : rows) offsets.push_back(r->offset);
        const float place = middle_of(offsets);
        std::erase_if(rows, [&](const Row* r) { return std::fabs(r->offset - place) > kSlotTolerance || r->offset > kFarBand * heights_[r->page]; });
        return rows;
    }

    // Numbers that grow with the pages, on half of them. A bare number can stand anywhere below the text.
    void find_growing_numbers() {
        std::map<long, Rows> by_offset;   // number minus page
        for (const Row& row : outer_) {
            const std::vector<long> numbers = numbers_in(row.text);
            const auto n = is_bare_number(row.key) && !numbers.empty() ? std::optional(numbers.front()) : number_at_the_edge(row.key, row.text);
            if (n && row.size <= 1.3f * body_size_) by_offset[*n - static_cast<long>(row.page)].push_back(&row);
        }
        for (const auto& [offset, rows] : by_offset) {
            Rows bare, with_words;
            std::map<std::string_view, std::size_t> counted;   // "question #"
            for (const Row* r : rows) {
                (is_bare_number(r->key) ? bare : with_words).push_back(r);
                if (is_word_and_number(r->key)) ++counted[r->key];
            }
            std::erase_if(with_words, [&](const Row* r) { return counted.contains(r->key) && 2 * counted[r->key] > rows.size(); });
            with_words = at_one_place(std::move(with_words));
            if (2 * (bare.size() + with_words.size()) < std::max(text_pages_, std::size_t{6})) continue;
            for (const Row& row : outer_) {   // the pages in front, counted "i", "ii", ...
                if (!bare.empty() && row.key == "#" && numbers_in(row.text).empty() && row.size == bare.front()->size) bare.push_back(&row);
            }
            bare.insert(bare.end(), with_words.begin(), with_words.end());
            take(std::move(bare), true);
        }
    }

    // Whether a row belongs to the header that is taken out already: its next row.
    bool goes_on_a_header(const Row& row, bool top) const {
        const BandLine* nearest = nullptr;
        for (const auto& [index, k] : in_band_[row.page]) {
            if (band_[k].remove && band_[k].top == top && (nearest == nullptr || band_[k].offset > nearest->offset)) nearest = &band_[k];
        }
        return nearest == nullptr || row.offset - nearest->offset <= 2.0f * std::max(row.size, pages_[row.page][nearest->index].size);
    }

    // The very same words at one place on many pages; or a title beside one that changes from chapter to chapter.
    void find_same_words(bool top) {
        std::map<std::string_view, Rows> by_text, by_first, by_last;
        for (const Row& row : outer_) {
            if (taken_.contains(&row)) continue;
            by_text[row.text].push_back(&row);
            if (!row.first.empty()) by_first[row.first].push_back(&row);
            if (!row.last.empty()) by_last[row.last].push_back(&row);
        }
        const auto on_many_pages = [&](const Rows& all) {
            Rows rows = at_one_place(all);
            std::erase_if(rows, [&](const Row* r) { return taken_.contains(r); });
            if (rows.size() < kManyPages) std::erase_if(rows, [&](const Row* r) { return !goes_on_a_header(*r, top); });
            const bool one_side = std::ranges::all_of(rows, [&](const Row* r) { return r->page % 2 == rows.front()->page % 2; });
            const double of_pages = static_cast<double>(text_pages_) / (one_side ? 2 : 1);
            if (rows.size() < 4 || static_cast<double>(rows.size()) < kMinRepeated * of_pages) rows.clear();
            return rows;
        };
        for (const auto& [text, all] : by_text) {
            Rows rows = on_many_pages(all);
            if (!rows.empty() && !take_turns(rows)) take(std::move(rows), false);
        }
        // The part that changes names a chapter: the same for some pages, and it does not come again. On a form ("Order
        // number | 4711", "Class | B") it tells something about its page.
        for (const auto* parts : {&by_first, &by_last}) {
            for (const auto& [text, all] : *parts) {
                Rows rows = on_many_pages(all);
                std::set<std::string_view> texts;
                std::size_t changes = 0;
                for (std::size_t k = 0; k < rows.size(); ++k) {
                    texts.insert(rows[k]->text);
                    changes += k == 0 || rows[k]->text != rows[k - 1]->text;
                }
                if (texts.size() > 1 && changes == texts.size() && 3 * texts.size() <= rows.size()) take(std::move(rows), false);
            }
        }
    }

    // Known from other pages, and printed in the same letters.
    void find_known(bool top) {
        for (const Row& row : outer_) {
            if (taken_.contains(&row) || is_bare_number(row.key) || row.offset > kFarBand * heights_[row.page] || !goes_on_a_header(row, top)) continue;
            std::optional<std::size_t> pattern;
            const bool known = std::ranges::all_of(row.lines, [&](std::size_t i) {
                const Line& line = pages_[row.page][i];
                const std::string key = furniture_key(line.text);
                const auto same = std::ranges::find_if(band_, [&](const BandLine& b) {
                    const Line& other = pages_[b.page][b.index];
                    return b.remove && b.top == top && b.key == key && other.font == line.font && other.bold == line.bold &&
                           std::fabs(other.size - line.size) < 0.05f * line.size;
                });
                if (same != band_.end()) pattern = same->pattern;
                return same != band_.end();
            });
            if (known) found_.push_back({{&row}, false, pattern});
        }
    }

    // Whether the words of these rows take turns with others at the same place: the values of a form, not a header.
    bool take_turns(const Rows& rows) const {
        const bool one_side = std::ranges::all_of(rows, [&](const Row* r) { return r->page % 2 == rows.front()->page % 2; });
        std::set<std::string_view> others;
        std::size_t runs = 0;
        bool inside = false;
        for (const Row& row : outer_) {
            if ((one_side && row.page % 2 != rows.front()->page % 2) || std::fabs(row.offset - rows.front()->offset) > kSlotTolerance) continue;
            const bool same = row.text == rows.front()->text;
            runs += same && !inside;
            if (!same) others.insert(row.text);
            inside = same;
        }
        return runs > others.size() + 1;
    }

    void take(Rows rows, bool number) {
        if (rows.empty()) return;
        taken_.insert(rows.begin(), rows.end());
        found_.push_back({std::move(rows), number, {}});
    }

    void mark_found(bool top) {
        for (const auto& [rows, number, pattern] : found_) {
            const bool many = rows.size() >= kManyPages, most = many && 3 * rows.size() >= 2 * text_pages_;
            for (const Row* row : rows) {
                for (const std::size_t i : row->lines) {
                    const auto [it, is_new] = in_band_[row->page].emplace(i, band_.size());
                    BandLine& line = is_new ? band_.emplace_back() : band_[it->second];
                    line.page = row->page;
                    line.index = i;
                    line.top = top;
                    line.offset = row->offset;
                    line.key = furniture_key(pages_[row->page][i].text);
                    line.remove = true;
                    line.page_number = number;
                    line.set_apart = most ? 0 : many ? kSameWordsGlued : kGluedToBody;
                    line.pattern = pattern.value_or(report_.patterns.size());
                }
            }
            if (!pattern) report_.patterns.emplace_back().top = top;
        }
    }

    const std::vector<std::vector<Line>>& pages_;
    std::span<const float> heights_;
    std::size_t text_pages_;
    std::vector<BandLine>& band_;
    FurnitureReport& report_;
    std::vector<std::map<std::size_t, std::size_t>> in_band_;   // line of the page -> its candidate
    float body_size_ = 0;
    std::vector<Row> outer_;
    std::vector<Found> found_;
    std::set<const Row*> taken_;
};

// Puts the head of a table back that stands on every page: rows of a table follow it on nearly all of its pages.
void put_back_table_heads(const std::vector<std::vector<Line>>& pages, std::vector<BandLine>& band) {
    std::vector<std::vector<bool>> removed(pages.size());
    std::map<std::pair<std::size_t, std::string_view>, std::vector<BandLine*>> lines_of;   // pattern and key
    for (std::size_t p = 0; p < pages.size(); ++p) removed[p].assign(pages[p].size(), false);
    for (BandLine& line : band) {
        if (!line.remove) continue;
        removed[line.page][line.index] = true;
        if (!line.page_number && line.top) lines_of[{line.pattern, line.key}].push_back(&line);
    }
    const auto heads_a_table_here = [&](const BandLine* c) {
        const std::vector<Line>& page = pages[c->page];
        const Line& head = page[c->index];
        const Line* next = nullptr;
        for (std::size_t i = 0; i < page.size(); ++i) {
            if (removed[c->page][i] || page[i].figure > 0 || page[i].text.empty() || page[i].baseline <= head.baseline + kSlotTolerance) continue;
            if (next == nullptr || page[i].baseline < next->baseline) next = &page[i];
        }
        return next != nullptr && next->baseline - head.baseline < kGluedToBody * head.size && heads_a_table(page, head.baseline, next->baseline);
    };
    for (bool again = true; again;) {   // from the body outwards: a head can have several rows
        again = false;
        std::vector<BandLine*> heads;
        for (const auto& [key, lines] : lines_of) {
            const auto count = static_cast<std::size_t>(std::ranges::count_if(lines, heads_a_table_here));
            if (5 * count >= 4 * lines.size()) heads.insert(heads.end(), lines.begin(), lines.end());
        }
        for (BandLine* line : heads) {
            if (!line->remove) continue;
            line->remove = removed[line->page][line->index] = false;
            again = true;
        }
    }
}

}  // namespace

static FurnitureReport remove_furniture_general(std::vector<std::vector<Line>>& pages,
                                                std::span<const float> page_heights,
                                                const FurnitureOptions& options) {
    FurnitureReport report;
    // A short document (two or three pages): a line must repeat on every page.
    if (pages.size() < 2) return report;
    const std::size_t min_pages = pages.size() > options.min_pages ? options.min_pages : pages.size();

    // 1. Candidates: the lines inside the top and bottom band of every page.
    std::vector<BandLine> band;
    // Pages with text in the body: an empty page that shows only its running
    // header (the back of a chapter page in a book) does not count against it.
    std::size_t side_pages[2] = {0, 0};   // of the right and of the left pages
    for (std::size_t p = 0; p < pages.size(); ++p) {
        const float height = p < page_heights.size() ? page_heights[p] : 0.0f;
        if (height <= 0) {
            side_pages[p % 2] += !pages[p].empty();
            continue;
        }
        side_pages[p % 2] += std::ranges::any_of(pages[p], [&](const Line& l) {
            const double centre = (l.y0 + l.y1) / 2.0;
            return l.figure == 0 && centre >= options.band * height && centre <= (1.0 - options.band) * height;
        });
    }
    const std::size_t text_pages = side_pages[0] + side_pages[1];
    for (std::size_t p = 0; p < pages.size(); ++p) {
        const float height = p < page_heights.size() ? page_heights[p] : 0.0f;
        if (height <= 0) continue;
        for (std::size_t i = 0; i < pages[p].size(); ++i) {
            const Line& line = pages[p][i];
            if (line.figure > 0) continue;   // the place of a figure, not text
            const double centre = (line.y0 + line.y1) / 2.0;
            const bool top = centre < options.band * height;
            const bool bottom = centre > (1.0 - options.band) * height;
            if (!top && !bottom) continue;
            BandLine candidate;
            candidate.page = p;
            candidate.index = i;
            candidate.top = top;
            candidate.offset = top ? line.baseline : height - line.baseline;
            candidate.key = furniture_key(line.text);
            set_affixes(candidate);
            band.push_back(std::move(candidate));
        }
    }

    // 2. Order: top zone first; inside a zone from the page edge inwards.
    std::ranges::sort(band, [](const BandLine& a, const BandLine& b) {
        if (a.top != b.top) return a.top;
        if (a.offset != b.offset) return a.offset < b.offset;
        if (a.page != b.page) return a.page < b.page;
        return a.index < b.index;
    });

    // blocked[zone][page]: a line that is NOT furniture lies further out.
    std::vector<bool> blocked[2] = {std::vector<bool>(pages.size(), false),
                                    std::vector<bool>(pages.size(), false)};

    // 3. Slot by slot: lines at the same distance from the page edge.
    for (std::size_t begin = 0; begin < band.size();) {
        std::size_t end = begin + 1;
        while (end < band.size() && band[end].top == band[begin].top &&
               band[end].offset - band[end - 1].offset <= kSlotTolerance) {
            ++end;
        }
        const std::span<BandLine> slot(band.data() + begin, end - begin);
        std::vector<bool>& zone_blocked = blocked[slot.front().top ? 0 : 1];
        begin = end;

        std::vector<std::size_t> slot_pages;
        for (const BandLine& line : slot) slot_pages.push_back(line.page);
        std::ranges::sort(slot_pages);
        slot_pages.erase(std::unique(slot_pages.begin(), slot_pages.end()), slot_pages.end());
        const double page_count = static_cast<double>(slot_pages.size());

        // The lines of one slot are sorted by offset, not by page: count pages
        // per text in page order so that "count a page once" works.
        std::vector<const BandLine*> by_page;
        for (const BandLine& line : slot) by_page.push_back(&line);
        std::ranges::sort(by_page, {}, &BandLine::page);
        PageCounter words, keys, heads, tails;
        for (const BandLine* line : by_page) {
            words.add(pages[line->page][line->index].text, line->page);
            keys.add(line->key, line->page);
            heads.add(line->head, line->page);
            tails.add(line->tail, line->page);
        }

        std::size_t repeated_pages = 0, attached_pages = 0;
        std::size_t previous_page = pages.size();
        for (const BandLine* line : by_page) {
            if (line->page == previous_page || keys.pages(line->key) < min_pages) continue;
            previous_page = line->page;
            ++repeated_pages;
        }
        for (const std::size_t page : slot_pages) {
            if (!zone_blocked[page]) ++attached_pages;
        }
        const auto [best_head, head_pages] = heads.most_common();
        const auto [best_tail, tail_pages] = tails.most_common();
        const bool same_head = head_pages >= min_pages &&
                               static_cast<double>(head_pages) >= kMinSameAffix * page_count;
        const bool same_tail = tail_pages >= min_pages &&
                               static_cast<double>(tail_pages) >= kMinSameAffix * page_count;

        // A page number at the start or the end of the line on most pages of
        // the slot: "6 CHAPTER 3. RESULTS", "iv CONTENTS", "Overview 12".
        const auto numbered = [](std::string_view key) {
            return key == "#" || key.starts_with("# ") || key.ends_with(" #");
        };
        std::size_t numbered_pages = 0;
        {
            std::size_t last = pages.size();
            for (const BandLine* line : by_page) {
                if (line->page == last || !numbered(line->key)) continue;
                last = line->page;
                ++numbered_pages;
            }
        }
        // The number of the page: a number in the line that grows with the
        // page ("10 Kinetis ... Rev. 2" on page 10, "11 ..." on page 11).
        {
            PageCounter offsets;
            const auto page_number_of = [&](const BandLine& line) { return number_at_the_edge(line.key, pages[line.page][line.index].text); };
            for (const BandLine* line : by_page) {
                if (const auto n = page_number_of(*line)) {
                    offsets.add(std::to_string(*n - static_cast<long>(line->page)), line->page);
                }
            }
            const auto [best_offset, offset_pages] = offsets.most_common();
            if (offset_pages >= min_pages && static_cast<double>(offset_pages) >= 0.5 * page_count) {
                const long offset = std::stol(best_offset);
                for (BandLine& line : slot) {
                    const auto n = page_number_of(line);
                    line.page_number = n && *n - static_cast<long>(line.page) == offset;
                }
            }
        }
        const bool same_number = numbered_pages >= min_pages &&
                                 static_cast<double>(numbered_pages) >= kMinSameAffix * page_count;

        const std::size_t side = slot_pages.front() % 2;
        const bool one_side = slot_pages.size() >= kMinPagesOneSide &&
                              page_count >= kMinCoverageOneSide * static_cast<double>(side_pages[side]) &&
                              std::ranges::all_of(slot_pages, [&](std::size_t p) { return p % 2 == side; });
        const bool is_furniture =
            slot_pages.size() >= min_pages &&
            (page_count >= kMinCoverage * static_cast<double>(text_pages) || one_side) &&
            static_cast<double>(attached_pages) >= kMinAttached * page_count &&
            (static_cast<double>(repeated_pages) >= kMinRepeated * page_count || same_head || same_tail ||
             same_number);

        // The style sheet makes a slot certain that repeats no text: a small style that stands in
        // this slot on nearly every page with text and nowhere else (a header that names the
        // chapter, a footer with the title of the page). Larger than the body it is a slide
        // title, not a header: the style sheet gives that role to small styles only.
        bool by_style = false;
        if (!is_furniture && options.styles != nullptr && slot_pages.size() >= 4 &&
            static_cast<double>(slot_pages.size()) >= 0.7 * static_cast<double>(text_pages) &&
            static_cast<double>(attached_pages) >= kMinAttached * page_count &&
            slot.size() * 10 <= slot_pages.size() * 12) {
            std::size_t styled = 0;
            for (const BandLine& line : slot) {
                styled += options.styles->role_of(pages[line.page][line.index]) == Role::Furniture;
            }
            by_style = styled * 10 >= slot.size() * 9;
        }

        if (!is_furniture && !by_style) {
            for (const std::size_t page : slot_pages) zone_blocked[page] = true;
            continue;
        }

        // Remove the lines that show the repetition; anything else in the
        // slot stays (and blocks the slots further in on its page).
        FurniturePattern pattern;
        pattern.top = slot.front().top;
        const std::size_t pattern_index = report.patterns.size();
        for (BandLine& line : slot) {
            const bool repeats = keys.pages(line.key) >= min_pages;
            const bool same_affix = (same_head && line.head == best_head) || (same_tail && line.tail == best_tail);
            // A line that only shares its first or last words with the others
            // is kept when it is the only text of its page: then it is the
            // content of the page, not a running header - unless it carries a
            // page number ("6 CHAPTER 3. RESULTS" on the empty back of a
            // chapter page in a book).
            const bool with_number = numbered(line.key);
            line.remove = repeats || (same_number && with_number) ||
                          (same_affix && (pages[line.page].size() > 1 || with_number)) ||
                          (by_style && options.styles->role_of(pages[line.page][line.index]) == Role::Furniture);
            line.pattern = pattern_index;
            const std::size_t same_words = words.pages(pages[line.page][line.index].text);
            if (static_cast<double>(keys.pages(line.key)) >= kEverywhere * static_cast<double>(text_pages)) line.set_apart = 0;
            if (same_words >= kManyPages) line.set_apart = 3 * same_words >= 2 * text_pages ? 0 : std::min(line.set_apart, kSameWordsGlued);
            if (!line.remove) zone_blocked[line.page] = true;
        }
        report.patterns.push_back(std::move(pattern));
    }

    // 3a. What stands further in, or elsewhere than on the other pages. A line that is glued to the body stops the search.
    put_back_glued(pages, band);
    FarRows far(pages, page_heights, text_pages, band, report);
    far.mark(true);
    far.mark(false);

    // 3b. Content that repeats is put back.
    put_back_table_heads(pages, band);
    put_back_glued(pages, band);

    // What each slot removed, after the lines glued to the body were put back.
    {
        std::vector<const BandLine*> by_page;
        for (const BandLine& line : band) {
            if (line.remove) by_page.push_back(&line);
        }
        std::ranges::stable_sort(by_page, {}, &BandLine::page);
        std::vector<std::vector<std::size_t>> removed_pages(report.patterns.size());
        std::vector<std::vector<std::string_view>> removed_keys(report.patterns.size());
        for (const BandLine* line : by_page) {
            FurniturePattern& pattern = report.patterns[line->pattern];
            const std::string& text = pages[line->page][line->index].text;
            if (pattern.sample.empty() && removed_pages[line->pattern].empty()) pattern.sample = text;
            if (pattern.page_text.empty()) pattern.page_text.resize(pages.size());
            if (pattern.page_text[line->page].empty()) pattern.page_text[line->page] = text;
            removed_pages[line->pattern].push_back(line->page);
            removed_keys[line->pattern].push_back(line->key);
        }
        for (std::size_t k = 0; k < report.patterns.size(); ++k) {
            auto& pages_of = removed_pages[k];
            pages_of.erase(std::unique(pages_of.begin(), pages_of.end()), pages_of.end());
            std::ranges::sort(removed_keys[k]);
            removed_keys[k].erase(std::unique(removed_keys[k].begin(), removed_keys[k].end()), removed_keys[k].end());
            report.patterns[k].pages = pages_of.size();
            report.patterns[k].variants = removed_keys[k].size();
        }
        std::erase_if(report.patterns, [](const FurniturePattern& p) { return p.pages == 0; });
    }

    // 4. Take the marked lines out of the pages.
    std::vector<std::vector<bool>> remove(pages.size());
    for (const BandLine& line : band) {
        if (!line.remove) continue;
        if (remove[line.page].empty()) remove[line.page].assign(pages[line.page].size(), false);
        remove[line.page][line.index] = true;
        ++report.removed_lines;
    }
    for (std::size_t p = 0; p < pages.size(); ++p) {
        if (remove[p].empty()) continue;
        std::vector<Line> kept;
        kept.reserve(pages[p].size());
        for (std::size_t i = 0; i < pages[p].size(); ++i) {
            if (!remove[p][i]) kept.push_back(std::move(pages[p][i]));
        }
        pages[p] = std::move(kept);
    }

    std::ranges::sort(report.patterns, [](const FurniturePattern& a, const FurniturePattern& b) {
        if (a.top != b.top) return a.top;
        if (a.pages != b.pages) return a.pages > b.pages;
        return a.sample < b.sample;
    });
    return report;
}

FurnitureReport remove_furniture(std::vector<std::vector<Line>>& pages,
                                 std::span<const float> page_heights,
                                 const FurnitureOptions& options) {
    FurnitureReport chrome;
    if (options.producer == Producer::Chrome && !pages.empty()) {
        remove_chrome_template(pages, page_heights, options.band, chrome);
    }
    FurnitureReport report = remove_furniture_general(pages, page_heights, options);
    if (chrome.removed_lines > 0) {
        report.removed_lines += chrome.removed_lines;
        report.patterns.insert(report.patterns.end(), std::make_move_iterator(chrome.patterns.begin()),
                               std::make_move_iterator(chrome.patterns.end()));
        std::ranges::sort(report.patterns, [](const FurniturePattern& a, const FurniturePattern& b) {
            if (a.top != b.top) return a.top;
            if (a.pages != b.pages) return a.pages > b.pages;
            return a.sample < b.sample;
        });
    }
    return report;
}

}  // namespace htpd
