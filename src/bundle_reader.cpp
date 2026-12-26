#include "htpd/bundle_reader.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <fstream>
#include <map>
#include <optional>
#include <system_error>
#include <unordered_map>

#include "htpd/json.hpp"
#include "htpd/text.hpp"
#include "htpd/unicode.hpp"

namespace htpd {

namespace fs = std::filesystem;

namespace {

using Lines = std::vector<std::string_view>;

Lines split_lines(std::string_view s) {
    Lines out;
    for (std::size_t from = 0;;) {
        const std::size_t end = s.find('\n', from);
        out.push_back(s.substr(from, end == std::string_view::npos ? end : end - from));
        if (end == std::string_view::npos) return out;
        from = end + 1;
    }
}

int whole_number(std::string_view s) {   // 0 when it is none
    int v = 0;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    return ec == std::errc{} && end == s.data() + s.size() ? std::max(v, 0) : 0;
}

// What stands between `before` and `after` in a line that has nothing else.
std::optional<std::string_view> between(std::string_view line, std::string_view before, std::string_view after) {
    if (line.size() < before.size() + after.size() || !line.starts_with(before) || !line.ends_with(after)) return std::nullopt;
    return line.substr(before.size(), line.size() - before.size() - after.size());
}

// Which line of a text is structure: nothing is inside a block (three backticks or more, until the same line again).
class Fences {
public:
    // True when the line belongs to a block: its first line, its last one, or one between them.
    bool inside(std::string_view line) {
        if (!ticks_.empty()) {
            if (line == ticks_) ticks_ = {};
            return true;
        }
        const std::size_t n = std::min(line.find_first_not_of('`'), line.size());
        if (n < 3) return false;
        ticks_ = line.substr(0, n);
        return true;
    }

private:
    std::string_view ticks_;
};

// ---- the fields at the top (YAML, as the converter writes it) ----

std::string scalar(std::string_view s) {
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
    if (s.size() < 2 || s.front() != '"') return std::string(s);
    std::string out;
    for (std::size_t i = 1; i < s.size() && s[i] != '"'; ++i) {
        if (s[i] != '\\' || i + 1 == s.size()) {
            out += s[i];
            continue;
        }
        const char e = s[++i];
        const std::size_t digits = e == 'x' ? 2 : e == 'u' ? 4 : e == 'U' ? 8 : 0;
        if (digits > 0) {
            std::uint32_t cp = 0;
            const std::string_view hex = s.substr(std::min(i + 1, s.size()), digits);
            std::from_chars(hex.data(), hex.data() + hex.size(), cp, 16);
            text::append_utf8(out, cp);
            i += hex.size();
        } else {
            out += e == 'n' ? '\n' : e == 'r' ? '\r' : e == 't' ? '\t' : e;
        }
    }
    return out;
}

// "title" -> its value, and "htpd.pages" for a field under "htpd:". Returns the first line after the fields.
std::size_t read_fields(const Lines& lines, std::map<std::string, std::string, std::less<>>& fields) {
    if (lines.empty() || lines[0] != "---") return 0;
    const auto end = std::find(lines.begin() + 1, lines.end(), "---");
    if (end == lines.end()) return 0;
    std::string group;
    for (auto it = lines.begin() + 1; it != end; ++it) {
        const std::size_t indent = std::min(it->find_first_not_of(' '), it->size());
        const std::string_view line = it->substr(indent);
        const std::size_t colon = line.find(':');
        if (colon == std::string_view::npos || line.starts_with('-') || (indent != 0 && indent != 2)) continue;
        const std::string key(line.substr(0, colon));
        if (indent == 0) group = key + ".";
        fields.emplace(indent == 0 ? key : group + key, scalar(line.substr(colon + 1)));
    }
    return static_cast<std::size_t>(end - lines.begin()) + 1;
}

std::vector<int> number_list(std::string_view s) {   // "[5, 6]"
    std::vector<int> out;
    int v = 0;
    bool digits = false;
    for (const char c : s) {
        if (c >= '0' && c <= '9' && v < 100'000'000) {
            v = v * 10 + (c - '0');
            digits = true;
        } else {
            if (digits) out.push_back(v);
            v = 0;
            digits = false;
        }
    }
    return out;
}

// ---- the text of a section ----

// "![F12: Clock tree](#F12)" for the figure "F12".
bool is_image_of(std::string_view line, std::string_view figure) {
    const auto rest = between(line, std::format("![{}: ", figure), ")");
    if (!rest) return false;
    std::size_t i = 0;
    while (i < rest->size() && (*rest)[i] != ']') i += (*rest)[i] == '\\' ? 2 : 1;
    if (!rest->substr(std::min(i, rest->size())).starts_with("](")) return false;
    const std::string_view target = rest->substr(i + 2);
    return !target.empty() && target.find_first_of(") \t") == std::string_view::npos;
}

bool is_figure_name(std::string_view s) {
    return s.size() > 1 && s[0] == 'F' && s.find_first_not_of("0123456789", 1) == std::string_view::npos;
}

// The blocks of the part "# Text" of a section (FORMAT.md section 4).
std::vector<BundleBlock> read_blocks(const Lines& lines, bool in_text) {
    std::vector<BundleBlock> blocks;
    int page = 0;
    std::string paragraph;
    bool open = false;   // a paragraph has begun
    const auto end_paragraph = [&] {
        if (open && !(paragraph == "_No text directly under this heading._" && page == 0 && blocks.empty())) {
            if (paragraph.starts_with('\\')) paragraph.erase(0, 1);   // FORMAT.md 4.3: not part of the text
            blocks.push_back({BundleBlock::Kind::Paragraph, std::move(paragraph), page});
        }
        paragraph.clear();
        open = false;
    };
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string_view line = lines[i];
        const std::size_t ticks = std::min(line.find_first_not_of('`'), line.size());
        if (ticks >= 3) {
            end_paragraph();
            std::string inner;
            const std::size_t first = i + 1;
            for (++i; i < lines.size() && lines[i] != line.substr(0, ticks); ++i) {
                if (!in_text) continue;
                if (i > first) inner += '\n';
                inner += lines[i];
            }
            if (in_text) {
                const bool table = line.substr(ticks) == "text";
                blocks.push_back({table ? BundleBlock::Kind::Table : BundleBlock::Kind::Code, std::move(inner), page});
            }
            continue;
        }
        if (line == "# Location" || line == "# Text" || line == "# Links" || line == "# Subsections" || line == "# Neighbours") {
            end_paragraph();
            in_text = line == "# Text";
            continue;
        }
        if (!in_text) continue;
        const auto number = between(line, "<!-- page ", " -->");
        const auto figure = between(line, "<!-- figure ", " -->");
        if (number && !number->empty() && number->find_first_not_of("0123456789") == std::string_view::npos) {
            end_paragraph();
            page = whole_number(*number);
        } else if (figure && is_figure_name(*figure)) {
            end_paragraph();
            if (i + 1 < lines.size() && is_image_of(lines[i + 1], *figure)) ++i;
        } else if (line.empty()) {
            end_paragraph();
        } else {
            if (open) paragraph += '\n';
            paragraph += line;
            open = true;
        }
    }
    end_paragraph();
    return blocks;
}

// The parents are named by ID. A section is never its own parent, also not around a corner.
void link_parents(Bundle& b, const std::vector<std::string>& parents) {
    std::unordered_map<std::string_view, int> by_id;
    for (std::size_t i = 0; i < b.sections.size(); ++i) by_id.try_emplace(b.sections[i].id, static_cast<int>(i));
    for (std::size_t i = 0; i < b.sections.size(); ++i) {
        const auto it = by_id.find(parents[i]);
        if (it == by_id.end()) continue;
        int up = it->second;
        while (up >= 0 && up != static_cast<int>(i)) up = b.sections[static_cast<std::size_t>(up)].parent;
        if (up < 0) b.sections[i].parent = it->second;
    }
}

}  // namespace

std::size_t Bundle::depth(std::size_t section) const {
    std::size_t d = 0;
    for (int up = sections[section].parent; up >= 0; up = sections[static_cast<std::size_t>(up)].parent) ++d;
    return d;
}

Result<std::string> read_file_bytes(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::error_code ec;
    const std::uintmax_t size = fs::file_size(file, ec);
    if (!in || ec) return fail(std::format("cannot read '{}'", file.string()));
    if (size > (std::uintmax_t{1} << 30)) return fail(std::format("'{}' is too large", file.string()));
    std::string out(static_cast<std::size_t>(size), '\0');
    in.read(out.data(), static_cast<std::streamsize>(out.size()));
    out.resize(static_cast<std::size_t>(in.gcount()));
    return out;
}

Result<Bundle> read_single_file(std::string_view content, std::string_view name) {
    if (!content.starts_with(kSingleFileStart)) return fail(std::format("'{}' is not an HTPD file", name));
    if (!unicode::is_utf8(content)) return fail(std::format("'{}' is damaged: it is not UTF-8", name));
    Lines lines = split_lines(content);
    std::map<std::string, std::string, std::less<>> fields;
    const std::size_t body = read_fields(lines, fields);
    if (body == 0) return fail(std::format("'{}' is damaged: its first lines have no end", name));
    Bundle b;
    b.title = fields.contains("title") ? fields["title"] : std::string(name);
    b.source_file = fields.contains("source_file") ? fields["source_file"] : std::string(name);
    b.pages = whole_number(fields["pages"]);

    // Where the sections begin; the pictures at the end are left out.
    struct Mark {
        std::size_t line;
        json::Value fields;
    };
    std::vector<Mark> marks;
    Fences fences;
    for (std::size_t i = body; i < lines.size(); ++i) {
        if (fences.inside(lines[i])) continue;
        if (lines[i] == "# Figures") {
            lines.resize(i);
            break;
        }
        if (const auto text = between(lines[i], "<!-- htpd section ", " -->")) {
            auto value = json::parse(*text);
            if (value && value->is(json::Value::Kind::Object)) marks.push_back({i, std::move(*value)});
        }
    }
    std::vector<std::string> parents;
    for (std::size_t k = 0; k < marks.size(); ++k) {
        const json::Value& f = marks[k].fields;
        const auto text_of = [&](const char* key) {
            const json::Value* v = f.find(key);
            return v == nullptr || v->is(json::Value::Kind::Null) ? std::string() : v->text;
        };
        const auto numbers_of = [&](const char* key) {
            std::vector<int> out;
            if (const json::Value* v = f.find(key)) {
                for (const json::Value& item : v->items) out.push_back(static_cast<int>(std::clamp<std::int64_t>(item.integer().value_or(0), 0, 1'000'000'000)));
            }
            return out;
        };
        BundleSection s;
        s.id = f.find("id") != nullptr ? text_of("id") : std::format("sections/{:04}", k + 1);
        s.number = text_of("number");
        s.ocr_pages = numbers_of("ocr");
        if (const std::vector<int> pages = numbers_of("pages"); pages.size() == 3) {
            s.page_start = pages[0];
            s.page_end = pages[1];
            s.span_page_end = pages[2];
        }
        parents.push_back(text_of("parent"));

        std::size_t from = marks[k].line + 1;
        std::size_t end = k + 1 < marks.size() ? marks[k + 1].line : lines.size();
        if (from < end && lines[from].starts_with("## [S")) {   // "## [S14] 4.1.5 Maximum frequency"
            const std::size_t close = lines[from].find("] ");
            const std::size_t digits = lines[from].find_first_not_of("0123456789", 5);
            if (close != std::string_view::npos && close == digits && digits > 5) s.title = lines[from++].substr(close + 2);
        }
        while (from < end && lines[from].empty()) ++from;
        if (from < end && lines[from].starts_with("Path: ")) ++from;   // the converter writes one such line, also when the text begins alike
        if (k + 1 == marks.size()) {   // the file ends with the name of the source
            while (end > from && (lines[end - 1].empty() || lines[end - 1].starts_with("[^source-pdf]: "))) --end;
        }
        Lines text(lines.begin() + static_cast<std::ptrdiff_t>(from), lines.begin() + static_cast<std::ptrdiff_t>(std::max(from, end)));
        Fences in_text;
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (!in_text.inside(text[i]) && text[i] == "<!-- htpd links -->") text.resize(i);
        }
        s.blocks = read_blocks(text, true);
        b.sections.push_back(std::move(s));
    }
    link_parents(b, parents);
    return b;
}

Result<Bundle> read_bundle_folder(const fs::path& folder) {
    auto document = read_file_bytes(folder / "document.md");
    if (!document) return fail(std::format("'{}' is no HTPD folder: it has no document.md", folder.string()));
    std::map<std::string, std::string, std::less<>> fields;
    if (!unicode::is_utf8(*document) || read_fields(split_lines(*document), fields) == 0) {
        return fail(std::format("'{}' is damaged", (folder / "document.md").string()));
    }
    Bundle b;
    b.title = fields["title"];
    b.source_file = fields.contains("htpd.source_file") ? fields["htpd.source_file"] : folder.stem().string();
    b.pages = whole_number(fields["htpd.pages"]);

    // NNNN-title.md, in the order of the numbers: 10000 comes after 9999.
    std::vector<std::pair<int, std::string>> files;
    std::error_code ec;
    for (fs::directory_iterator it(folder / "sections", ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        std::error_code no_file;
        if (!name.ends_with(".md") || name == "index.md" || !it->is_regular_file(no_file)) continue;
        const int n = whole_number(name.substr(0, name.find('-')));
        files.emplace_back(n > 0 ? n : 1 << 30, name);
    }
    std::ranges::sort(files);
    std::vector<std::string> parents;
    for (const auto& [n, name] : files) {
        auto content = read_file_bytes(folder / "sections" / name);
        if (!content || !unicode::is_utf8(*content)) continue;
        const Lines lines = split_lines(*content);
        fields.clear();
        const std::size_t body = read_fields(lines, fields);
        if (body == 0) continue;
        BundleSection s;
        s.id = "sections/" + name.substr(0, name.size() - 3);
        s.title = fields["title"];
        s.number = fields["htpd.number"];
        s.page_start = whole_number(fields["htpd.page_start"]);
        s.page_end = whole_number(fields["htpd.page_end"]);
        s.span_page_end = whole_number(fields["htpd.span_page_end"]);
        s.ocr_pages = number_list(fields["htpd.ocr_pages"]);
        s.blocks = read_blocks(Lines(lines.begin() + static_cast<std::ptrdiff_t>(body), lines.end()), false);
        parents.push_back(fields["htpd.parent"]);
        b.sections.push_back(std::move(s));
    }
    link_parents(b, parents);
    return b;
}

}  // namespace htpd
