#include "htpd/contents.hpp"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <map>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "htpd/figures.hpp"
#include "htpd/headings.hpp"
#include "htpd/text.hpp"

namespace htpd {

namespace {

constexpr std::size_t kFewestEntries = 5;     // entries whose numbers agree: fewer are no proof
constexpr std::size_t kFewestOnPage = 3;      // ... of which a page needs this many to be a page of the list
constexpr std::size_t kFewestDots = 4;        // signs in a row that lead the eye to the page number

constexpr bool is_digit(char c) { return c >= '0' && c <= '9'; }
constexpr bool is_ascii_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// ---- the titles of the text ---------------------------------------------------

// A heading or a caption. `key` holds its letters and digits (text::skeleton); `page` counts from 1.
struct Title {
    std::string key;
    int page = 0;
    bool caption = false;
};

class Titles {
public:
    void add(std::string key, int page, bool caption) {
        if (key.size() < 3) return;
        by_start_[key.substr(0, kStart)].push_back(titles_.size());
        titles_.push_back({std::move(key), page, caption});
    }

    // Calls `use` with every title that may begin at the start of `text` (letters and digits only).
    template <class Use>
    void that_may_start(std::string_view text, Use use) const {
        for (std::size_t n = std::min(kStart, text.size()); n >= 3; --n) {
            const auto found = by_start_.find(std::string(text.substr(0, n)));
            if (found == by_start_.end()) continue;
            for (const std::size_t i : found->second) use(titles_[i]);
        }
    }

private:
    static constexpr std::size_t kStart = 8;   // bytes of a key that find it; a shorter key is found as a whole
    std::vector<Title> titles_;
    std::unordered_map<std::string, std::vector<std::size_t>> by_start_;
};

// A list may name a title without its number, or without the word "Chapter", "Figure" or "Table".
Titles titles_of(const std::vector<Section>& sections) {
    Titles titles;
    const auto add_caption = [&](std::string_view text, int page) {
        const std::string_view start = text.substr(0, text::cut_at(text, 300));
        if (!is_figure_caption(start) && !is_table_caption(start)) return;
        titles.add(text::skeleton(start), page, true);
        const std::size_t word = start.find_first_of("0123456789");
        if (word != std::string_view::npos) titles.add(text::skeleton(start.substr(word)), page, true);
    };
    for (const Section& s : sections) {
        if (s.source != HeadingSource::None && s.source != HeadingSource::Pages) {
            const int page = s.page_start + 1;
            const std::string whole = text::skeleton(s.title);
            titles.add(whole, page, false);
            std::string_view rest;
            if (const auto number = parse_section_number(s.title, rest); number && !rest.empty()) {
                const std::string bare = text::skeleton(rest);
                if (std::string numbered = text::skeleton(number->text) + bare; numbered != whole) titles.add(std::move(numbered), page, false);
                titles.add(bare, page, false);
            }
        }
        for (const Paragraph& p : s.paragraphs) {
            if (p.kind == ParagraphKind::Text) {
                add_caption(p.text, p.page + 1);
            } else if (p.kind == ParagraphKind::Rows) {
                std::string first = p.text.substr(0, p.text.find('\n'));
                std::ranges::replace(first, '|', ' ');
                add_caption(text::collapse_spaces(first), p.page + 1);
            }
        }
    }
    return titles;
}

// ---- the page number of an entry ----------------------------------------------

// "12" is {"", 12}; "iv" is {"roman", 4}; "3-12", page 12 of chapter 3, is {"3-", 12}.
struct PageNumber {
    std::string kind;
    int number = 0;
};

std::optional<int> roman(std::string_view s) {
    int sum = 0, before = 0;
    for (std::size_t i = s.size(); i-- > 0;) {
        int value = 0;
        switch (s[i]) {
            case 'i': case 'I': value = 1; break;
            case 'v': case 'V': value = 5; break;
            case 'x': case 'X': value = 10; break;
            case 'l': case 'L': value = 50; break;
            default: return std::nullopt;
        }
        sum += value < before ? -value : value;
        before = std::max(before, value);
    }
    return sum > 0 ? std::optional<int>(sum) : std::nullopt;
}

std::optional<PageNumber> page_number(std::string_view s) {
    if (s.empty() || s.size() > 8) return std::nullopt;
    std::size_t digits = 0;
    while (digits < s.size() && is_digit(s[s.size() - 1 - digits])) ++digits;
    if (digits == 0) {
        const auto value = roman(s);
        return value ? std::optional<PageNumber>({"roman", *value}) : std::nullopt;
    }
    if (digits > 4) return std::nullopt;
    int number = 0;
    for (const char c : s.substr(s.size() - digits)) number = 10 * number + (c - '0');
    const std::string_view chapter = s.substr(0, s.size() - digits);
    const bool plain = chapter.empty();
    const bool of_chapter = chapter.size() >= 2 && chapter.size() <= 4 && chapter.back() == '-' &&
                            (text::is_all_digits(chapter.substr(0, chapter.size() - 1)) || (chapter.size() == 2 && is_ascii_letter(chapter[0])));
    if (number == 0 || (!plain && !of_chapter)) return std::nullopt;
    return PageNumber{std::string(chapter), number};
}

// ---- dots ---------------------------------------------------------------------

// The bytes of a sign that leads the eye from a title to its page, at s[i] - and for how many dots it counts.
struct Dot {
    std::size_t bytes = 0, dots = 0;
};
Dot dot_at(std::string_view s, std::size_t i) {
    if (s[i] == '.' || s[i] == '_') return {1, 1};
    if (static_cast<unsigned char>(s[i]) < 0x80) return {};
    const std::string_view rest = s.substr(i);
    if (rest.starts_with("\u2026")) return {3, 3};   // the three dots in one character
    if (rest.starts_with("\u00B7")) return {2, 1};
    if (rest.starts_with("\u2024")) return {3, 1};
    return {};
}

// A run of such signs: "title ........ 12".
struct Leader {
    std::size_t begin = 0, end = 0;   // with the blanks around it
    std::size_t entry_end = 0;        // the end of the page number behind it
};

bool has_letter(std::string_view s) { return text::letter_count(s) > 0; }

// The runs of dots with a title in front and a page number behind; with `all`, every run of dots.
std::vector<Leader> leaders_in(std::string_view s, bool all = false) {
    std::vector<Leader> out;
    std::size_t entry = 0;   // where the entry begins
    for (std::size_t i = 0; i < s.size();) {
        if (dot_at(s, i).bytes == 0) {
            ++i;
            continue;
        }
        std::size_t begin = i, end = i, dots = 0;
        while (end < s.size()) {
            const Dot dot = dot_at(s, end);
            if (dot.bytes > 0) {
                dots += dot.dots;
                end += dot.bytes;
            } else if (s[end] == ' ' && end + 1 < s.size() && dot_at(s, end + 1).bytes > 0) {
                ++end;
            } else {
                break;
            }
        }
        i = end;
        if (dots < kFewestDots) continue;
        while (begin > entry && s[begin - 1] == ' ') --begin;
        while (end < s.size() && s[end] == ' ') ++end;
        std::size_t from = end;
        while (from < s.size() && (s[from] == ' ' || s[from] == '|')) ++from;
        std::size_t to = from;
        while (to < s.size() && s[to] != ' ' && s[to] != '|' && s[to] != '\n') ++to;
        const bool leads = page_number(s.substr(from, to - from)).has_value();
        if (all || (leads && has_letter(s.substr(entry, begin - entry)))) out.push_back({begin, end, to});
        if (leads) entry = to;
    }
    return out;
}

// The same text with one space for each of these runs.
std::string without_leaders(std::string_view s, bool all = false) {
    std::string out;
    std::size_t from = 0;
    for (const Leader& l : leaders_in(s, all)) {
        out += s.substr(from, l.begin - from);
        out += ' ';
        from = l.end;
    }
    out += s.substr(from);
    return out;
}

// ---- the entries of a list ----------------------------------------------------

struct Entry {
    std::size_t begin = 0, end = 0;   // bytes in the paragraph: the title with its page number
    PageNumber number;
    std::vector<int> pages;           // of the titles it can mean
    bool caption = false;
    bool sure = false;
};

// Text that stands on one page: a paragraph, cut where a new page begins in it, or a line of a table or a listing.
struct Unit {
    std::size_t section = 0, paragraph = 0;
    std::size_t begin = 0, end = 0;   // bytes in the paragraph
    int page = 0;                     // from 1
    std::vector<Entry> entries;
    std::vector<Leader> leaders;      // bytes counted from `begin`
    bool numbered = false;            // it ends with a page number and has a title before it
};

// The letters and digits of a text, and where in it the character of each of their bytes begins and ends.
struct Letters {
    std::string text;
    std::vector<std::size_t> begin, end;

    explicit Letters(std::string_view s) {
        text.reserve(s.size());
        begin.reserve(s.size());
        end.reserve(s.size());
        for (std::size_t i = 0; i < s.size();) {
            const std::size_t from = i;
            if (static_cast<unsigned char>(s[i]) < 0x80) {   // almost every character: the same as below, faster
                const char c = s[i++];
                if (!is_digit(c) && !is_ascii_letter(c)) continue;
                text.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
                begin.push_back(from);
                end.push_back(i);
                continue;
            }
            text::decode_utf8(s, i);
            const std::string one = text::skeleton(s.substr(from, i - from));
            text += one;
            begin.insert(begin.end(), one.size(), from);
            end.insert(end.end(), one.size(), i);
        }
    }
};

// The page number that begins with letter `i` of the text, when only signs stand before it and it is a word of its own.
struct Behind {
    PageNumber number;
    std::size_t end = 0;
};
std::optional<Behind> number_behind(std::string_view s, const Letters& letters, std::size_t i) {
    if (i == 0 || i >= letters.begin.size()) return std::nullopt;
    const std::size_t at = letters.begin[i];
    if (letters.end[i - 1] == at) return std::nullopt;   // it touches the title
    const char before = s[at - 1];
    if (is_digit(s[at]) ? before == '(' || before == '[' || before == '-' : before != ' ' && before != '|' && before != '.') return std::nullopt;
    std::size_t end = at;
    while (end < s.size() && s[end] != ' ' && s[end] != '|') ++end;
    auto number = page_number(s.substr(at, end - at));
    return number ? std::optional<Behind>({std::move(*number), end}) : std::nullopt;
}

// True when a part of a caption says more than "Figure 3".
bool names_something(std::string_view key) {
    const std::size_t digit = key.find_first_of("0123456789");
    return digit != std::string_view::npos && key.find_first_not_of("0123456789", digit) != std::string_view::npos;
}

// The entry that begins at `begin` in `s`: the longest title of the text with a page number behind it. `page` is the
// page the text stands on: a list of figures is no list of its own entries.
std::optional<Entry> entry_at(std::string_view s, std::size_t begin, const Letters& letters, const Titles& titles, int page) {
    const std::size_t i = static_cast<std::size_t>(std::ranges::upper_bound(letters.end, begin) - letters.end.begin());
    const std::string_view text = std::string_view(letters.text).substr(i);
    std::optional<Entry> best;
    std::size_t best_size = 0;
    titles.that_may_start(text, [&](const Title& t) {
        std::size_t size = static_cast<std::size_t>(std::ranges::mismatch(text, t.key).in1 - text.begin());
        if (t.caption ? t.page == page : size < t.key.size()) return;
        // The text of a caption may go on in the document: the entry ends where a page number follows.
        for (; size >= std::max<std::size_t>(best_size, 3); --size) {
            if (size < t.key.size() && !names_something(text.substr(0, size))) return;
            if (const auto behind = number_behind(s, letters, i + size)) {
                if (size > best_size) best = Entry{begin, behind->end, behind->number, {}, t.caption, false};
                best_size = size;
                best->pages.push_back(t.page);
                return;
            }
            if (!t.caption) return;
        }
    });
    return best;
}

std::vector<std::size_t> word_starts(std::string_view s) {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != ' ' && s[i] != '|' && (i == 0 || s[i - 1] == ' ' || s[i - 1] == '|')) out.push_back(i);
    }
    return out;
}

void find_entries(Unit& unit, std::string_view s, const Titles& titles) {
    unit.leaders = leaders_in(s);
    const std::size_t last = s.find_last_not_of(" |");
    if (last == std::string_view::npos) return;
    const std::size_t word = s.find_last_of(" |", last);
    unit.numbered = word != std::string_view::npos && page_number(s.substr(word + 1, last - word)) && has_letter(s.substr(0, word));
    if (!unit.numbered && unit.leaders.empty()) return;

    constexpr std::size_t kTries = 3;   // words that may stand before the first entry ("Contents 1 Introduction 3")
    const Letters letters(s);
    const std::vector<std::size_t> words = word_starts(s);
    std::size_t tries = 0;
    for (std::size_t w = 0; w < words.size();) {
        std::size_t next = w + 1;
        if (auto entry = entry_at(s, words[w], letters, titles, unit.page)) {
            const std::size_t end = entry->end;
            unit.entries.push_back(std::move(*entry));
            while (next < words.size() && words[next] < end) ++next;
            tries = 0;
        } else if (++tries >= kTries && unit.entries.empty()) {
            // Not an entry of ours: go on behind the next dots with their number.
            const auto leader = std::ranges::find_if(unit.leaders, [&](const Leader& l) { return l.entry_end > words[w]; });
            if (leader == unit.leaders.end()) return;
            while (next < words.size() && words[next] < leader->entry_end) ++next;
            tries = 0;
        }
        w = next;
    }
}

std::vector<Unit> units_of(const std::vector<Section>& sections, const Titles& titles) {
    std::vector<Unit> units;
    const auto add = [&](std::size_t section, std::size_t paragraph, std::size_t begin, std::size_t end, int page) {
        Unit unit{section, paragraph, begin, end, page + 1, {}, {}, false};
        find_entries(unit, std::string_view(sections[section].paragraphs[paragraph].text).substr(begin, end - begin), titles);
        units.push_back(std::move(unit));
    };
    for (std::size_t s = 0; s < sections.size(); ++s) {
        for (std::size_t k = 0; k < sections[s].paragraphs.size(); ++k) {
            const Paragraph& p = sections[s].paragraphs[k];
            if (p.kind == ParagraphKind::Figure || p.kind == ParagraphKind::Note) continue;
            int page = p.page;
            auto next = p.page_starts.begin();
            const bool lines = p.kind != ParagraphKind::Text;
            for (std::size_t from = 0; from < p.text.size();) {
                while (next != p.page_starts.end() && next->first <= from) page = (next++)->second;
                std::size_t end = lines ? std::min(p.text.find('\n', from), p.text.size()) : p.text.size();
                if (next != p.page_starts.end() && next->first < end) end = next->first;
                add(s, k, from, end, page);
                from = lines && end < p.text.size() && p.text[end] == '\n' ? end + 1 : end;
            }
        }
    }
    return units;
}

// The distance between the printed number and the page of the PDF, for each kind of numbers, where the entries agree.
std::map<std::string, int> distances(const std::vector<Unit>& units) {
    std::map<std::string, std::map<int, std::size_t>> votes;
    std::map<std::string, std::size_t> all;
    std::map<int, std::size_t> on_page;
    for (const Unit& u : units) on_page[u.page] += u.entries.size();
    for (const Unit& u : units) {
        if (on_page[u.page] < kFewestOnPage && u.leaders.empty()) continue;   // a title and a number by chance
        for (const Entry& e : u.entries) {
            ++all[e.number.kind];
            std::vector<int> seen;
            for (const int page : e.pages) {
                const int distance = page - e.number.number;
                if (std::ranges::find(seen, distance) != seen.end()) continue;
                seen.push_back(distance);
                ++votes[e.number.kind][distance];
            }
        }
    }
    std::map<std::string, int> out;
    std::size_t agreeing = 0;
    for (const auto& [kind, by_distance] : votes) {
        const auto best = std::ranges::max_element(by_distance, {}, [](const auto& v) { return v.second; });
        // One entry alone proves nothing, unless its number is the page itself ("iii" on page 3).
        const bool one = best->second == 1 && !(kind == "roman" && best->first == 0);
        if (one || 10 * best->second < 6 * all[kind]) continue;
        out[kind] = best->first;
        agreeing += best->second;
    }
    if (agreeing < kFewestEntries) out.clear();
    return out;
}

// ---- leaving out --------------------------------------------------------------

// Pages one after the other with a list, and what its entries are.
struct Run {
    int first = 0, last = 0;
    std::size_t sure = 0, other = 0;
    std::size_t captions = 0, below = 0;
    bool noted = false;       // its note is written
    bool rest = false;        // some of its entries stay
};

std::string note(const Run& r) {
    const std::string pages = r.first == r.last ? std::format("page {}", r.first) : std::format("pages {}-{}", r.first, r.last);
    const char* what = r.captions == r.sure ? "List of figures or tables" : "Contents of the document";
    const char* titles = r.captions == 0 ? "headings" : r.captions == r.sure ? "captions" : "headings and captions";
    return std::format("[{} on {} left out: the same titles are the {} {}{}]", what, pages, titles, 2 * r.below >= r.sure ? "below" : "above",
                       r.rest ? "; its other entries:" : ".");
}

// What stays of a text: everything but its sure entries. Numbers alone between two of them - the section number of a
// title that the text shows without it, a page number that stands apart - say nothing without the entry.
std::string rest_of(const Unit& unit, std::string_view s) {
    std::string out;
    const auto keep = [&](std::string_view piece) {
        if (!has_letter(piece)) return;
        std::string kept = without_leaders(piece, true);
        std::ranges::replace(kept, '|', ' ');
        kept = text::collapse_spaces(kept);
        if (!kept.empty() && !out.empty()) out += ' ';
        out += kept;
    };
    std::size_t from = 0;
    for (const Entry& e : unit.entries) {
        if (!e.sure) continue;
        keep(s.substr(from, e.begin - from));
        from = e.end;
    }
    keep(s.substr(from));
    return out;
}

}  // namespace

std::size_t leave_out_printed_lists(std::vector<Section>& sections) {
    const Titles titles = titles_of(sections);
    std::vector<Unit> units = units_of(sections, titles);

    // Which entries are certain, and on which pages the lists stand.
    const std::map<std::string, int> distance = distances(units);
    struct OnPage {
        std::size_t sure = 0, other = 0, leaders = 0;
    };
    std::map<int, OnPage> pages;
    for (Unit& u : units) {
        OnPage& page = pages[u.page];
        page.leaders += u.leaders.size();
        std::size_t sure = 0;
        for (Entry& e : u.entries) {
            const auto known = distance.find(e.number.kind);
            e.sure = known != distance.end() && std::ranges::any_of(e.pages, [&](int p) {
                         return std::abs(p - e.number.number - known->second) <= 1;   // a page more or less: the list may be older
                     });
            sure += e.sure;
        }
        page.sure += sure;
        page.other += std::max(u.entries.size(), std::max<std::size_t>(u.leaders.size(), u.numbered)) - sure;
    }
    std::vector<Run> runs;
    for (const auto& [page, on] : pages) {
        const bool goes_on = !runs.empty() && runs.back().last + 1 == page && on.sure > 0;
        if (on.sure < kFewestOnPage && !goes_on) continue;
        if (!goes_on) runs.push_back({page, page, 0, 0, 0, 0, false, false});
        Run& run = runs.back();
        run.last = page;
        run.sure += on.sure;
        run.other += on.other;
    }
    std::erase_if(runs, [](const Run& r) { return r.other > r.sure; });
    const auto run_of = [&](int page) -> Run* {
        const auto it = std::ranges::find_if(runs, [&](const Run& r) { return r.first <= page && page <= r.last; });
        return it == runs.end() ? nullptr : &*it;
    };

    // What stays of every unit; the runs learn what their notes must say.
    std::vector<std::string> kept(units.size());
    std::vector<bool> changed(units.size(), false);
    std::size_t left_out = 0;
    for (std::size_t i = 0; i < units.size(); ++i) {
        const Unit& u = units[i];
        const std::string_view s = std::string_view(sections[u.section].paragraphs[u.paragraph].text).substr(u.begin, u.end - u.begin);
        Run* const run = run_of(u.page);
        const std::size_t sure = run == nullptr ? 0 : static_cast<std::size_t>(std::ranges::count_if(u.entries, &Entry::sure));
        if (sure > 0) {
            kept[i] = rest_of(u, s);
            changed[i] = true;
            left_out += sure;
            for (const Entry& e : u.entries) {
                if (!e.sure) continue;
                run->captions += e.caption;
                run->below += e.pages.front() > u.page;
            }
        } else if (!u.leaders.empty() && pages[u.page].leaders >= kFewestOnPage) {
            kept[i] = without_leaders(s);
            changed[i] = true;
        }
        if (run != nullptr && (sure > 0 ? !kept[i].empty() : u.numbered || !u.leaders.empty())) run->rest = true;
    }

    // The sections again, from the units that stay. The note stands where the first entry of its list stood.
    std::size_t i = 0;
    for (std::size_t section = 0; section < sections.size(); ++section) {
        std::vector<Paragraph>& paragraphs = sections[section].paragraphs;
        std::vector<Paragraph> again;
        again.reserve(paragraphs.size() + 1);
        for (std::size_t k = 0; k < paragraphs.size(); ++k) {
            const std::size_t first = i;
            while (i < units.size() && units[i].section == section && units[i].paragraph == k) ++i;
            const auto touched = [&](std::size_t u) { return changed[u]; };
            if (std::ranges::none_of(std::views::iota(first, i), touched)) {
                again.push_back(std::move(paragraphs[k]));
                continue;
            }
            Paragraph rest{0, paragraphs[k].kind, {}};
            rest.table = paragraphs[k].table;
            std::optional<Paragraph> said;
            const char joint = rest.kind == ParagraphKind::Text ? ' ' : '\n';
            int page = 0;
            for (std::size_t u = first; u < i; ++u) {
                Run* const run = changed[u] ? run_of(units[u].page) : nullptr;
                if (run != nullptr && !run->noted) {
                    run->noted = true;
                    said = Paragraph{units[u].page - 1, ParagraphKind::Note, note(*run)};
                }
                const std::string text = changed[u] ? kept[u] : paragraphs[k].text.substr(units[u].begin, units[u].end - units[u].begin);
                if (text.empty()) continue;
                if (rest.text.empty()) rest.page = units[u].page - 1;
                else if (rest.text.back() != joint) rest.text += joint;
                if (page != 0 && units[u].page != page) rest.page_starts.emplace_back(rest.text.size(), units[u].page - 1);
                page = units[u].page;
                rest.text += text;
            }
            const bool blank = rest.text.find_first_not_of(" \n") == std::string::npos;
            const bool before = said && !blank && rest.page < said->page;   // text of the page before the list
            if (said && !before) again.push_back(*said);
            if (!blank) again.push_back(std::move(rest));
            if (before) again.push_back(*said);
        }
        paragraphs = std::move(again);
    }
    return left_out;
}

}  // namespace htpd
