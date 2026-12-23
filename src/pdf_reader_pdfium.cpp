// HTPD - PDF reader implemented with PDFium (the PDF engine used by Chrome).
//
// Everything PDFium-specific is in this one file. It turns each page into a
// list of glyphs in "display space" (see types.hpp) so that no other part of
// HTPD has to know about page rotation, text matrices or PDF coordinates.
#include "htpd/pdf_reader.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>

#include <fpdf_catalog.h>
#include <fpdf_doc.h>
#include <fpdf_edit.h>
#include <fpdf_structtree.h>
#include <fpdf_text.h>
#include <fpdf_transformpage.h>
#include <fpdfview.h>

#include "htpd/signs.hpp"
#include "htpd/text.hpp"

namespace htpd {

namespace {

// PDFium must be initialised once per process and destroyed at exit.
struct Library {
    Library() { FPDF_InitLibrary(); }
    ~Library() { FPDF_DestroyLibrary(); }
};

void ensure_library() {
    static Library library;
}

struct PageCloser {
    void operator()(FPDF_PAGE p) const { FPDF_ClosePage(p); }
};
struct TextPageCloser {
    void operator()(FPDF_TEXTPAGE p) const { FPDFText_ClosePage(p); }
};
struct BitmapCloser {
    void operator()(FPDF_BITMAP p) const { FPDFBitmap_Destroy(p); }
};
using PagePtr = std::unique_ptr<std::remove_pointer_t<FPDF_PAGE>, PageCloser>;
using TextPagePtr = std::unique_ptr<std::remove_pointer_t<FPDF_TEXTPAGE>, TextPageCloser>;
using BitmapPtr = std::unique_ptr<std::remove_pointer_t<FPDF_BITMAP>, BitmapCloser>;

std::string last_error_text() {
    switch (FPDF_GetLastError()) {
        case FPDF_ERR_FILE:     return "the file was not found or could not be opened";
        case FPDF_ERR_FORMAT:   return "this is not a PDF file, or it is damaged";
        case FPDF_ERR_PASSWORD: return "a password is required, or the password is wrong";
        case FPDF_ERR_SECURITY: return "the PDF uses an unsupported security scheme";
        case FPDF_ERR_PAGE:     return "a page was not found or has a content error";
        default:                return "unknown PDFium error";
    }
}

// Glyphs may be tilted by up to this angle before they count as "rotated
// text" (vertical labels, diagonal watermarks). 30 degrees keeps slanted fonts.
constexpr float kMaxTilt = 0.5236f;

constexpr std::size_t kMaxOutlineEntries = 200000;
constexpr int kMaxOutlineDepth = 32;

// The page's user-space -> display-space transform. PDFium is asked for it
// (via FPDF_PageToDevice) so that /Rotate and the crop box are handled by the
// same code that Chrome uses to draw the page.
// A hash of the stored data of a picture and its size in pixels: a picture
// that a PDF shows on many pages has the same key on each of them.
std::uint64_t image_key(FPDF_PAGEOBJECT object) {
    const unsigned long size = FPDFImageObj_GetImageDataRaw(object, nullptr, 0);
    std::uint64_t h = 1469598103934665603ull;   // FNV-1a
    const auto mix = [&](std::uint64_t v) {
        for (int i = 0; i < 8; ++i) {
            h ^= (v >> (8 * i)) & 0xFF;
            h *= 1099511628211ull;
        }
    };
    if (size > 0) {
        std::vector<unsigned char> data(size);
        FPDFImageObj_GetImageDataRaw(object, data.data(), size);
        for (const unsigned char c : data) {
            h ^= c;
            h *= 1099511628211ull;
        }
    }
    unsigned int w = 0, ht = 0;
    FPDFImageObj_GetImagePixelSize(object, &w, &ht);
    mix(size);
    mix((static_cast<std::uint64_t>(w) << 32) | ht);
    return h;
}

Affine page_affine(FPDF_PAGE page, float width, float height) {
    constexpr double kScale = 100.0;    // device units per point, for precision
    constexpr double kProbe = 1000.0;
    const int size_x = std::max(1, static_cast<int>(std::lround(width * kScale)));
    const int size_y = std::max(1, static_cast<int>(std::lround(height * kScale)));

    int x0 = 0, y0 = 0, x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    const bool ok =
        FPDF_PageToDevice(page, 0, 0, size_x, size_y, 0, 0.0, 0.0, &x0, &y0) &&
        FPDF_PageToDevice(page, 0, 0, size_x, size_y, 0, kProbe, 0.0, &x1, &y1) &&
        FPDF_PageToDevice(page, 0, 0, size_x, size_y, 0, 0.0, kProbe, &x2, &y2);
    if (!ok) return Affine{1, 0, 0, -1, 0, height};   // plain upright page

    // Without scaling the linear part is a pure rotation/flip: snap to it.
    const auto unit = [&](int delta) {
        const double v = delta / (kProbe * kScale);
        const double r = std::round(v);
        return static_cast<float>(std::fabs(v - r) < 1e-3 ? r : v);
    };
    Affine t;
    t.a = unit(x1 - x0);
    t.b = unit(y1 - y0);
    t.c = unit(x2 - x0);
    t.d = unit(y2 - y0);
    t.e = static_cast<float>(x0 / kScale);
    t.f = static_cast<float>(y0 / kScale);
    return t;
}

// A then B: the transform that applies `first`, then `second`.
Affine then(const Affine& first, const Affine& second) {
    Affine r;
    r.a = second.a * first.a + second.c * first.b;
    r.b = second.b * first.a + second.d * first.b;
    r.c = second.a * first.c + second.c * first.d;
    r.d = second.b * first.c + second.d * first.d;
    r.e = second.a * first.e + second.c * first.f + second.e;
    r.f = second.b * first.e + second.d * first.f + second.f;
    return r;
}

// The quarter turn (0 to 3, clockwise on the screen) in which most of the
// text of a page runs, or 0 when most of it is upright or it is not clear.
// A landscape table printed sideways on a portrait page, or a page whose
// /Rotate turns its text, is then read like any other page; only text that
// runs another way than the rest of its page counts as rotated.
int main_text_direction(FPDF_TEXTPAGE tp, int count, const Affine& to_display) {
    std::size_t quarters[4] = {0, 0, 0, 0};
    std::size_t counted = 0;
    constexpr double kQuarter = 1.5707963267948966;
    for (int i = 0; i < count; ++i) {
        FS_MATRIX m{1, 0, 0, 1, 0, 0};
        if (!FPDFText_GetMatrix(tp, i, &m)) continue;
        const double dx = to_display.a * m.a + to_display.c * m.b;
        const double dy = to_display.b * m.a + to_display.d * m.b;
        if (dx == 0 && dy == 0) continue;
        const double angle = std::atan2(dy, dx);              // y grows downwards: +90 = runs down
        const double q = std::round(angle / kQuarter);
        if (std::fabs(angle - q * kQuarter) > kMaxTilt) continue;
        ++quarters[(static_cast<int>(q) % 4 + 4) % 4];
        ++counted;
    }
    int best = 0;
    for (int q = 1; q < 4; ++q) {
        if (quarters[q] > quarters[best]) best = q;
    }
    return best != 0 && quarters[best] * 2 > counted ? best : 0;
}

// The transform that turns a page by `quarters` so that its main text runs
// left to right; it also gives the size of the turned page.
Affine turn(int quarters, float& width, float& height) {
    const float w = width, h = height;
    Affine r;
    switch (quarters) {
        case 1: r = {0, -1, 1, 0, 0, w}; std::swap(width, height); break;   // text ran down
        case 2: r = {-1, 0, 0, -1, w, h}; break;                             // upside down
        case 3: r = {0, 1, -1, 0, h, 0}; std::swap(width, height); break;   // text ran up
        default: break;
    }
    return r;
}

bool name_says_bold(std::string_view font_name) {
    const std::string n = text::to_lower_ascii(font_name);
    return n.contains("bold") || n.contains("black") || n.contains("heavy") ||
           n.contains("demi") || n.ends_with("-bd") || n.ends_with(",bd");
}

bool name_says_italic(std::string_view font_name) {
    const std::string n = text::to_lower_ascii(font_name);
    return n.contains("italic") || n.contains("oblique") || n.ends_with("-it") || n.ends_with(",it") ||
           n.ends_with("-ital");
}

constexpr bool is_space_like(char32_t cp) {
    return cp == U' ' || cp == U'\t' || cp == 0x00A0 || (cp >= 0x2000 && cp <= 0x200A) ||
           cp == 0x202F || cp == 0x205F || cp == 0x3000;
}

constexpr bool is_invisible(char32_t cp) {
    return cp == 0x00AD || (cp >= 0x200B && cp <= 0x200F) || cp == 0x2060 || cp == 0xFEFF;
}

// An accent set by itself over or under a letter: ` ¨ ¯ ´ ¸ ˆ ˇ ˘ ˙ ˚ ˛ ˜ ˝ and the combining marks.
constexpr bool is_accent(char32_t cp) {
    return cp == U'`' || cp == 0x00A8 || cp == 0x00AF || cp == 0x00B4 || cp == 0x00B8 || (cp >= 0x02C6 && cp <= 0x02DD) ||
           (cp >= 0x0300 && cp <= 0x036F);
}

std::string meta_text(FPDF_DOCUMENT doc, const char* tag) {
    const unsigned long needed = FPDF_GetMetaText(doc, tag, nullptr, 0);
    if (needed <= 2) return {};
    std::vector<unsigned char> buffer(needed);
    FPDF_GetMetaText(doc, tag, buffer.data(), needed);
    return text::collapse_spaces(text::sanitize_utf8(text::utf16le_to_utf8(buffer)));
}

std::string bookmark_title(FPDF_BOOKMARK bookmark) {
    const unsigned long needed = FPDFBookmark_GetTitle(bookmark, nullptr, 0);
    if (needed <= 2) return {};
    std::vector<unsigned char> buffer(needed);
    FPDFBookmark_GetTitle(bookmark, buffer.data(), needed);
    // Bookmark titles may contain line breaks and tabs: make them spaces first.
    std::string title = text::utf16le_to_utf8(buffer);
    for (char& c : title) {
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    }
    return text::collapse_spaces(text::sanitize_utf8(title));
}

void walk_outline(FPDF_DOCUMENT doc, FPDF_BOOKMARK parent, int level,
                  std::vector<OutlineEntry>& out, std::unordered_set<const void*>& seen) {
    if (level > kMaxOutlineDepth) return;
    for (FPDF_BOOKMARK bm = FPDFBookmark_GetFirstChild(doc, parent); bm != nullptr;
         bm = FPDFBookmark_GetNextSibling(doc, bm)) {
        // Damaged files can contain loops; never visit a bookmark twice.
        if (!seen.insert(bm).second || out.size() >= kMaxOutlineEntries) return;

        OutlineEntry entry;
        entry.level = level;
        entry.title = bookmark_title(bm);

        FPDF_DEST dest = FPDFBookmark_GetDest(doc, bm);
        if (dest == nullptr) {
            const FPDF_ACTION action = FPDFBookmark_GetAction(bm);
            if (action != nullptr && FPDFAction_GetType(action) == PDFACTION_GOTO) {
                dest = FPDFAction_GetDest(doc, action);
            }
        }
        if (dest != nullptr) {
            entry.page = FPDFDest_GetDestPageIndex(doc, dest);
            FPDF_BOOL has_x = 0, has_y = 0, has_zoom = 0;
            FS_FLOAT x = 0, y = 0, zoom = 0;
            if (FPDFDest_GetLocationInPage(dest, &has_x, &has_y, &has_zoom, &x, &y, &zoom)) {
                if (has_x) entry.user_x = x;
                if (has_y) entry.user_y = y;
            }
        }
        out.push_back(std::move(entry));
        walk_outline(doc, bm, level + 1, out, seen);
    }
}

bool name_says_monospace(std::string_view font_name) {
    const std::string n = text::to_lower_ascii(font_name);
    for (const char* hint : {"mono", "courier", "consol", "typewriter", "cmtt", "menlo", "monaco"}) {
        if (n.contains(hint)) return true;
    }
    return false;
}

// One font of the document. Whether it is monospace is MEASURED: the PDF
// flag for it is often missing or wrong, and font names say little
// ("Monotype Corsiva" is not a monospace font).
//
// What is measured is how far the pen moves from one character to the next
// one in the same word. That is the width a character takes on the line, and
// in a monospace font it is the same for every character.
struct FontState {
    std::string name;                // without the subset tag
    bool italic = false;
    bool decided = false;
    bool monospace = false;          // until decided: the guess from flag and name
    float min_advance = 1e9f;
    float max_advance = 0;
    double sum_advance = 0;
    int samples = 0;
    std::vector<char32_t> seen;      // different characters measured so far

    // Enough different characters to compare their widths.
    static constexpr std::size_t kCharacters = 12;
    // Largest width difference (in em) a monospace font shows after rounding.
    static constexpr float kTolerance = 0.03f;

    void measure(char32_t cp, float advance_em) {
        if (advance_em < 0.05f || advance_em > 2.0f) return;   // combining marks, broken fonts
        min_advance = std::min(min_advance, advance_em);
        max_advance = std::max(max_advance, advance_em);
        sum_advance += advance_em;
        ++samples;
        if (std::ranges::find(seen, cp) == seen.end()) seen.push_back(cp);
        if (seen.size() >= kCharacters) {
            decided = true;
            monospace = max_advance - min_advance < kTolerance;
        }
    }
};

}  // namespace

namespace {

// The words under a box of the page, in the order of the text: what a link
// says. `by_height` holds (centre y, index) of every glyph that is not a space,
// sorted, so only the glyphs at the height of the box are looked at.
std::string words_in(const std::vector<Glyph>& glyphs, const std::vector<std::pair<float, std::size_t>>& by_height,
                     float x0, float y0, float x1, float y1) {
    auto it = std::ranges::lower_bound(by_height, std::pair<float, std::size_t>{y0 - 1, 0});
    std::vector<std::size_t> inside;
    for (; it != by_height.end() && it->first <= y1 + 1; ++it) {
        const Glyph& g = glyphs[it->second];
        const float cx = (g.x0 + g.x1) / 2;
        if (cx >= x0 - 1 && cx <= x1 + 1) inside.push_back(it->second);
    }
    std::ranges::sort(inside);
    std::string text;
    for (std::size_t k = 0; k < inside.size(); ++k) {
        // anything between two glyphs of the link (a space, a glyph outside the box) is a gap
        if (k > 0 && inside[k] != inside[k - 1] + 1) text.push_back(' ');
        text::append_utf8(text, glyphs[inside[k]].cp);
    }
    return text;
}

// The links of a page that jump to another place of the same document. Links
// to the web, to other files and actions are not kept.
void read_links(FPDF_DOCUMENT doc, FPDF_PAGE page, PageText& out) {
    int position = 0;
    FPDF_LINK link = nullptr;
    std::vector<std::pair<float, std::size_t>> by_height;
    bool indexed = false;
    while (FPDFLink_Enumerate(page, &position, &link)) {
        FPDF_DEST dest = FPDFLink_GetDest(doc, link);
        if (dest == nullptr) {
            const FPDF_ACTION action = FPDFLink_GetAction(link);
            if (action != nullptr && FPDFAction_GetType(action) == PDFACTION_GOTO) dest = FPDFAction_GetDest(doc, action);
        }
        if (dest == nullptr) continue;
        const int target = FPDFDest_GetDestPageIndex(doc, dest);
        if (target < 0) continue;
        FS_RECTF rect;
        if (!FPDFLink_GetAnnotRect(link, &rect)) continue;
        PageLink pl;
        float xs[4], ys[4];
        out.user_to_display.apply(rect.left, rect.bottom, xs[0], ys[0]);
        out.user_to_display.apply(rect.right, rect.bottom, xs[1], ys[1]);
        out.user_to_display.apply(rect.left, rect.top, xs[2], ys[2]);
        out.user_to_display.apply(rect.right, rect.top, xs[3], ys[3]);
        pl.x0 = std::min({xs[0], xs[1], xs[2], xs[3]});
        pl.x1 = std::max({xs[0], xs[1], xs[2], xs[3]});
        pl.y0 = std::min({ys[0], ys[1], ys[2], ys[3]});
        pl.y1 = std::max({ys[0], ys[1], ys[2], ys[3]});
        if (!indexed) {
            for (std::size_t i = 0; i < out.glyphs.size(); ++i) {
                const Glyph& g = out.glyphs[i];
                if (!g.is_space) by_height.emplace_back((g.y0 + g.y1) / 2, i);
            }
            std::ranges::sort(by_height);
            indexed = true;
        }
        pl.text = words_in(out.glyphs, by_height, pl.x0, pl.y0, pl.x1, pl.y1);
        pl.target_page = target;
        FPDF_BOOL has_x = 0, has_y = 0, has_zoom = 0;
        FS_FLOAT x = 0, y = 0, zoom = 0;
        if (FPDFDest_GetLocationInPage(dest, &has_x, &has_y, &has_zoom, &x, &y, &zoom) && has_y) {
            pl.has_target_point = true;
            pl.target_x = has_x ? x : 0;
            pl.target_y = y;
        }
        out.links.push_back(std::move(pl));
    }
}


// ---- tagged PDF ------------------------------------------------------------

std::string wide_text(unsigned long needed, const std::function<void(void*, unsigned long)>& fetch) {
    if (needed <= 2 || needed > (1u << 20)) return {};
    std::vector<unsigned char> buffer(needed);
    fetch(buffer.data(), needed);
    return text::collapse_spaces(text::sanitize_utf8(text::utf16le_to_utf8(buffer)));
}

std::string element_type(FPDF_STRUCTELEMENT e) {
    std::string type = wide_text(FPDF_StructElement_GetType(e, nullptr, 0),
                                 [&](void* b, unsigned long n) { FPDF_StructElement_GetType(e, b, n); });
    if (type.empty()) {
        type = wide_text(FPDF_StructElement_GetRawType(e, nullptr, 0), [&](void* b, unsigned long n) {
            FPDF_StructElement_GetRawType(e, static_cast<FPDF_WCHAR*>(b), n);
        });
    }
    return type;
}

// RowSpan / ColSpan of a table cell, from its attribute objects.
void read_spans(FPDF_STRUCTELEMENT e, TagNode& node) {
    const int attributes = FPDF_StructElement_GetAttributeCount(e);
    for (int a = 0; a < attributes && a < 16; ++a) {
        const FPDF_STRUCTELEMENT_ATTR attr = FPDF_StructElement_GetAttributeAtIndex(e, a);
        if (attr == nullptr) continue;
        for (const auto& [name, target] : {std::pair{"RowSpan", &node.row_span}, std::pair{"ColSpan", &node.col_span}}) {
            const FPDF_STRUCTELEMENT_ATTR_VALUE value = FPDF_StructElement_Attr_GetValue(attr, name);
            float number = 0;
            if (value != nullptr && FPDF_StructElement_Attr_GetType(value) == FPDF_OBJECT_NUMBER &&
                FPDF_StructElement_Attr_GetNumberValue(value, &number) && number >= 1 && number <= 1000) {
                *target = static_cast<int>(number);
            }
        }
    }
}

constexpr int kMaxTagDepth = 64;
constexpr std::size_t kMaxTagNodes = 200000;

void read_node(FPDF_STRUCTELEMENT e, int parent, int depth, PageTags& out) {
    if (depth > kMaxTagDepth || out.nodes.size() >= kMaxTagNodes) return;
    const int index = static_cast<int>(out.nodes.size());
    TagNode node;
    node.parent = parent;
    node.type = element_type(e);
    if (node.type == "TH" || node.type == "TD") read_spans(e, node);
    if (node.type == "Figure") {
        node.alt = wide_text(FPDF_StructElement_GetAltText(e, nullptr, 0),
                             [&](void* b, unsigned long n) { FPDF_StructElement_GetAltText(e, b, n); });
    }
    out.nodes.push_back(std::move(node));
    const int count = std::min(FPDF_StructElement_CountChildren(e), 100000);
    for (int k = 0; k < count; ++k) {
        const FPDF_STRUCTELEMENT child = FPDF_StructElement_GetChildAtIndex(e, k);
        if (child != nullptr) {
            const int child_index = static_cast<int>(out.nodes.size());
            if (child_index >= static_cast<int>(kMaxTagNodes)) break;
            out.nodes[static_cast<std::size_t>(index)].kids.push_back({child_index, -1});
            read_node(child, index, depth + 1, out);
        } else if (const int mcid = FPDF_StructElement_GetChildMarkedContentID(e, k); mcid >= 0) {
            out.nodes[static_cast<std::size_t>(index)].kids.push_back({-1, mcid});
        }
    }
}

// The structure tree of a page: empty for a page of a PDF without tags.
PageTags read_tags(FPDF_PAGE page) {
    PageTags tags;
    struct TreeCloser {
        void operator()(FPDF_STRUCTTREE t) const { FPDF_StructTree_Close(t); }
    };
    const std::unique_ptr<std::remove_pointer_t<FPDF_STRUCTTREE>, TreeCloser> tree(FPDF_StructTree_GetForPage(page));
    if (!tree) return tags;
    const int count = std::min(FPDF_StructTree_CountChildren(tree.get()), 100000);
    for (int k = 0; k < count; ++k) {
        const FPDF_STRUCTELEMENT root = FPDF_StructTree_GetChildAtIndex(tree.get(), k);
        if (root == nullptr) continue;
        tags.roots.push_back(static_cast<int>(tags.nodes.size()));
        read_node(root, -1, 0, tags);
    }
    return tags;
}

Box common_part(const Box& a, const Box& b) {
    return {std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
}

// What the marks of a text object say: its marked-content ID and whether it is
// an /Artifact (content that is not part of the document: header, footer, page
// number, watermark). PDFium does not give the value of a name in a mark's
// dictionary, so the /Type of the artifact (Pagination, Layout ...) is not known.
struct ObjectMarks {
    std::int32_t mcid = -1;
    bool artifact = false;
};

ObjectMarks object_marks(FPDF_PAGEOBJECT object) {
    ObjectMarks marks;
    marks.mcid = FPDFPageObj_GetMarkedContentID(object);
    if (marks.mcid >= 0) return marks;
    const int count = std::min(FPDFPageObj_CountMarks(object), 32);
    for (int k = 0; k < count && !marks.artifact; ++k) {
        const FPDF_PAGEOBJECTMARK mark = FPDFPageObj_GetMark(object, static_cast<unsigned long>(k));
        unsigned long bytes = 0;
        if (mark == nullptr || !FPDFPageObjMark_GetName(mark, nullptr, 0, &bytes) || bytes > 64) continue;
        std::vector<unsigned char> name(bytes);
        if (!FPDFPageObjMark_GetName(mark, reinterpret_cast<FPDF_WCHAR*>(name.data()), bytes, &bytes) ||
            text::utf16le_to_utf8(name) != "Artifact") {
            continue;
        }
        marks.artifact = true;
    }
    return marks;
}

// The crops of a form (a picture placed on the page), in display space: for each text object in it what is
// left of `area` inside the clip paths around it (their bounding boxes: a path is never larger than its box).
void find_crops(FPDF_PAGEOBJECT object, const Affine& to_display, Box area,
                std::unordered_map<FPDF_PAGEOBJECT, Box>& crops) {
    const int type = FPDFPageObj_GetType(object);
    if (type != FPDF_PAGEOBJ_TEXT && type != FPDF_PAGEOBJ_FORM) return;
    const FPDF_CLIPPATH clip = FPDFPageObj_GetClipPath(object);
    const int paths = FPDFClipPath_CountPaths(clip);
    for (int p = 0; p < paths; ++p) {
        Box box{INFINITY, INFINITY, -INFINITY, -INFINITY};
        const int segments = FPDFClipPath_CountPathSegments(clip, p);
        for (int s = 0; s < segments; ++s) {
            float x = 0, y = 0, dx = 0, dy = 0;
            if (!FPDFPathSegment_GetPoint(FPDFClipPath_GetPathSegment(clip, p, s), &x, &y)) continue;
            to_display.apply(x, y, dx, dy);
            box = {std::min(box.x0, dx), std::min(box.y0, dy), std::max(box.x1, dx), std::max(box.y1, dy)};
        }
        if (box.x0 <= box.x1) area = common_part(area, box);
    }
    if (type == FPDF_PAGEOBJ_TEXT) {
        crops.emplace(object, area);
        return;
    }
    FS_MATRIX m{1, 0, 0, 1, 0, 0};
    FPDFPageObj_GetMatrix(object, &m);
    const Affine inside = then(Affine{m.a, m.b, m.c, m.d, m.e, m.f}, to_display);
    const int objects = FPDFFormObj_CountObjects(object);
    for (int i = 0; i < objects; ++i) {
        find_crops(FPDFFormObj_GetObject(object, static_cast<unsigned long>(i)), inside, area, crops);
    }
}

// Which characters nobody can see because a picture was cropped: it often still holds the whole page of an
// older version of the document. They are judged in pieces - a line, or the part of it that has one crop: a
// piece of which anything can be seen stays whole. Everything else stays too: text outside the page or under
// a frame of the page itself, and all of a page that shows no text (there the text lies in the wrong place).
std::vector<bool> hidden_characters(FPDF_PAGE page, FPDF_TEXTPAGE tp, int count, const Affine& to_display) {
    constexpr Box kNoCrop{-INFINITY, -INFINITY, INFINITY, INFINITY};
    std::vector<bool> hidden(static_cast<std::size_t>(std::max(count, 0)), false);
    std::unordered_map<FPDF_PAGEOBJECT, Box> crops;
    const int objects = FPDFPage_CountObjects(page);
    for (int i = 0; i < objects; ++i) {
        const FPDF_PAGEOBJECT object = FPDFPage_GetObject(page, i);
        if (FPDFPageObj_GetType(object) == FPDF_PAGEOBJ_FORM) find_crops(object, to_display, kNoCrop, crops);
    }
    const auto display_box = [&](double xa, double ya, double xb, double yb) {
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        to_display.apply(static_cast<float>(xa), static_cast<float>(ya), x0, y0);
        to_display.apply(static_cast<float>(xb), static_cast<float>(yb), x1, y1);
        return Box{std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1)};
    };
    // A form that shows on more than three quarters of the page is no cropped picture but the page itself.
    FS_RECTF edges{};
    FPDF_GetPageBoundingBox(page, &edges);
    const Box whole = display_box(edges.left, edges.bottom, edges.right, edges.top);
    std::erase_if(crops, [&](const auto& entry) {
        const Box seen = common_part(entry.second, whole);
        return seen.width() > 0 && seen.height() > 0 &&
               seen.width() * seen.height() > 0.75f * whole.width() * whole.height();
    });
    if (crops.empty()) return hidden;

    bool page_shows_text = false;
    Box crop = kNoCrop;        // of the piece
    int begin = 0;             // its first character
    bool has_text = false, seen = false;
    const auto end_piece = [&](int end) {
        if (has_text && !seen) std::fill(hidden.begin() + begin, hidden.begin() + end, true);
        page_shows_text |= seen;
        begin = end;
        has_text = seen = false;
    };
    for (int i = 0; i < count; ++i) {
        const char32_t cp = FPDFText_GetUnicode(tp, i);
        if (cp == U'\r' || cp == U'\n') end_piece(i);
        if (cp <= 0x20 || is_space_like(cp) || FPDFText_IsGenerated(tp, i) == 1) continue;
        const auto it = crops.find(FPDFText_GetTextObject(tp, i));
        const Box& own = it != crops.end() ? it->second : kNoCrop;
        if (own != crop) {
            end_piece(i);
            crop = own;
        }
        has_text = true;
        double left = 0, right = 0, bottom = 0, top = 0, origin_x = 0, origin_y = 0;
        if (!FPDFText_GetCharBox(tp, i, &left, &right, &bottom, &top) ||
            !FPDFText_GetCharOrigin(tp, i, &origin_x, &origin_y)) {
            seen = true;   // its place is not known
            continue;
        }
        const auto cut_away = [&](const Box& b) {
            return b.x1 <= crop.x0 || b.x0 >= crop.x1 || b.y1 <= crop.y0 || b.y0 >= crop.y1;
        };
        // Its box and the point where it starts: some fonts give a wrong box.
        seen |= !cut_away(display_box(left, bottom, right, top)) ||
                !cut_away(display_box(origin_x, origin_y, origin_x, origin_y));
    }
    end_piece(count);
    if (!page_shows_text) std::ranges::fill(hidden, false);
    return hidden;
}

// The text matrix `m` turns the text on the page: a vertical label, a watermark.
bool is_rotated(const FS_MATRIX& m, const Affine& to_display) {
    const float dx = to_display.a * m.a + to_display.c * m.b;
    const float dy = to_display.b * m.a + to_display.d * m.b;
    return (dx != 0 || dy != 0) && std::fabs(std::atan2(dy, dx)) > kMaxTilt;
}

// A code without a meaning: the PDF says nothing about what the character is.
constexpr bool is_no_character(char32_t cp) {
    return cp < 0x20 || (cp >= 0x7F && cp < 0xA0) || signs::is_private(cp) || (cp >= 0xFFF0 && cp <= 0xFFFF);
}

// What single characters of a page look like, cut out of the drawing of their text.
class CharacterPictures {
public:
    CharacterPictures(FPDF_DOCUMENT doc, FPDF_PAGE page, FPDF_TEXTPAGE tp) : doc_(doc), page_(page), tp_(tp) {}

    struct Look {
        std::array<int, 4> box{};   // in 1/50 of the font size, from the point where the character starts
        bool seen = false;          // it draws something (without its picture: it has a box)
        bool whole = false;         // ... and all of it is in the picture
        signs::Picture picture{};
    };

    // Of the character i of PDFium's list. Without its picture: only the box, which is much faster.
    Look look(int i, bool with_picture);

private:
    // On one page no more than this many pixels are drawn, and a character that is looked at counts as so many: a
    // page made to be slow is not read to its end. Of 1,359 pages of articles none needs a tenth of it.
    static constexpr double kMostWork = 4e7, kWorkOfLook = 2e4;

    struct Drawing {
        FPDF_PAGEOBJECT object = nullptr;      // a piece of text
        BitmapPtr bitmap;
        double left = 0, top = 0, scale = 0;   // its corner in the space of the object; pixels per unit
    };
    const Drawing& drawing_of(FPDF_PAGEOBJECT object, const FS_MATRIX& place, float size);

    FPDF_DOCUMENT doc_;
    FPDF_PAGE page_;
    FPDF_TEXTPAGE tp_;
    Drawing drawing_;   // the last one: the characters come piece by piece
    double work_ = 0;
};

constexpr int kFine = signs::kSide * 3;   // a place of the picture is measured at 3 x 3 points

const CharacterPictures::Drawing& CharacterPictures::drawing_of(FPDF_PAGEOBJECT object, const FS_MATRIX& place, float size) {
    Drawing& d = drawing_;
    if (d.object == object) return d;
    d = {};
    d.object = object;
    float left = 0, bottom = 0, right = 0, top = 0;
    if (!FPDFPageObj_GetBounds(object, &left, &bottom, &right, &top)) return d;
    d.left = left;
    d.top = top;
    d.scale = kFine / (signs::kSpan * std::fabs(size) * std::hypot(place.c, place.d));
    constexpr double kMaxPixels = 4e6;
    const double pixels = (right - left) * d.scale * (top - bottom) * d.scale;
    if (pixels > kMaxPixels || (work_ += pixels) > kMostWork) return d;
    d.bitmap.reset(FPDFTextObj_GetRenderedBitmap(doc_, page_, object, static_cast<float>(d.scale)));
    return d;
}

CharacterPictures::Look CharacterPictures::look(int i, bool with_picture) {
    Look result;
    const FPDF_PAGEOBJECT object = FPDFText_GetTextObject(tp_, i);
    FS_MATRIX m{}, place{};   // of the text on the page, and in the space of its object (the form it stands in)
    float size = 0;
    double x = 0, y = 0, left = 0, right = 0, bottom = 0, top = 0;
    if (object == nullptr || !FPDFText_GetMatrix(tp_, i, &m) || !FPDFPageObj_GetMatrix(object, &place) ||
        !FPDFTextObj_GetFontSize(object, &size) || !FPDFText_GetCharOrigin(tp_, i, &x, &y) ||
        !FPDFText_GetCharBox(tp_, i, &left, &right, &bottom, &top)) {
        return result;
    }
    const double turn = static_cast<double>(m.a) * m.d - static_cast<double>(m.b) * m.c;
    const double turn_in_object = static_cast<double>(place.a) * place.d - static_cast<double>(place.b) * place.c;
    if (size == 0 || std::fabs(turn) < 1e-9 || std::fabs(turn_in_object) < 1e-9) return result;
    // Back from the page to the text: how far a point is from the start of the character, in font sizes.
    const auto from_start = [&](double px, double py) {
        const double dx = px - x, dy = py - y;
        return std::pair{(m.d * dx - m.c * dy) / turn / size, (m.a * dy - m.b * dx) / turn / size};
    };
    double u0 = INFINITY, u1 = -INFINITY, v0 = INFINITY, v1 = -INFINITY;
    for (const auto& [px, py] : {std::pair{left, bottom}, {left, top}, {right, bottom}, {right, top}}) {
        const auto [u, v] = from_start(px, py);
        u0 = std::min(u0, u);
        u1 = std::max(u1, u);
        v0 = std::min(v0, v);
        v1 = std::max(v1, v);
    }
    const auto rounded = [](double v) { return static_cast<int>(std::lround(std::clamp(v, -9.0, 9.0) * 50)); };
    result.box = {rounded(u0), rounded(u1), rounded(v0), rounded(v1)};
    result.seen = u1 - u0 >= 0.01 && v1 - v0 >= 0.01;   // a space has no box
    if (!with_picture || !result.seen || (work_ += kWorkOfLook) > kMostWork) return result;
    constexpr double kLeft = -signs::kLeft, kRight = kLeft + signs::kSpan, kTop = signs::kAbove, kBottom = kTop - signs::kSpan;
    constexpr double kOver = 0.05;
    const bool fits = u0 > kLeft - kOver && u1 < kRight + kOver && v0 > kBottom - kOver && v1 < kTop + kOver;

    const Drawing& d = drawing_of(object, place, size);
    if (!d.bitmap) return result;   // it was too large to be drawn, or it could not be
    // The start of the character in the space of the object.
    const double tx = (m.d * (x - m.e) - m.c * (y - m.f)) / turn, ty = (m.a * (y - m.f) - m.b * (x - m.e)) / turn;
    const auto* pixels = static_cast<const std::uint8_t*>(FPDFBitmap_GetBuffer(d.bitmap.get()));
    const int width = FPDFBitmap_GetWidth(d.bitmap.get()), height = FPDFBitmap_GetHeight(d.bitmap.get());
    const int stride = FPDFBitmap_GetStride(d.bitmap.get());
    std::array<int, signs::kSide * signs::kSide> ink{};
    for (int row = 0; row < kFine; ++row) {
        const double v = kTop - (row + 0.5) * signs::kSpan / kFine;
        for (int column = 0; column < kFine; ++column) {
            const double u = kLeft + (column + 0.5) * signs::kSpan / kFine;
            constexpr double kNextTo = 0.03;
            if (u < u0 - kNextTo || u > u1 + kNextTo) continue;   // of the character before or after it
            const double px = place.a * (tx + u * size) + place.c * (ty + v * size) + place.e;
            const double py = place.b * (tx + u * size) + place.d * (ty + v * size) + place.f;
            const int across = static_cast<int>(std::floor((px - d.left) * d.scale));
            const int down = static_cast<int>(std::floor((d.top - py) * d.scale));
            if (across < 0 || down < 0 || across >= width || down >= height) continue;
            const std::uint8_t coverage = pixels[static_cast<std::ptrdiff_t>(down) * stride + 4 * across + 3];
            ink[static_cast<std::size_t>(row / 3 * signs::kSide + column / 3)] += coverage;
        }
    }
    const int most = std::ranges::max(ink);
    result.seen = most >= 9 * 40;
    result.whole = result.seen && fits;
    if (result.whole) {
        std::ranges::transform(ink, result.picture.begin(), [&](int v) { return static_cast<std::uint8_t>(v * 255 / most); });
    }
    return result;
}

// One glyph for two characters ("=" and the stroke through it): PDFium gives each of them the box of the glyph.
bool is_part_of_glyph(FPDF_TEXTPAGE tp, int i, int count) {
    const auto box = [&](int k) {
        std::array<double, 4> b{};
        FPDFText_GetCharBox(tp, k, &b[0], &b[1], &b[2], &b[3]);
        return b;
    };
    const auto same = [&](int k) {
        return k >= 0 && k < count && FPDFText_GetTextObject(tp, k) == FPDFText_GetTextObject(tp, i) && box(k) == box(i);
    };
    return same(i - 1) || same(i + 1);
}

// With the tag of the subset ("ABCDEF+Name").
std::string font_name(FPDF_FONT font) {
    std::string name(FPDFFont_GetBaseFontName(font, nullptr, 0), '\0');
    FPDFFont_GetBaseFontName(font, name.data(), name.size());
    while (name.ends_with('\0')) name.pop_back();
    return name;
}

// What the pages read so far have shown of a font, for its signs.
struct SignFont {
    bool text = false;   // a font of text: what the PDF says about its characters is believed
    std::map<std::pair<char32_t, std::array<int, 4>>, signs::Reading> seen;   // by code and box
};
using SignFonts = std::unordered_map<std::string, SignFont>;   // by name

// Signs that the PDF gives a wrong code or none, read from what they look like (signs.hpp): position in PDFium's
// list -> the sign, or 0 for a character without a code that is not certain.
//
// Wrong codes stand in fonts that hold only a few signs. In a font of text the PDF is believed: one that shows a word
// (three letters or digits side by side, not all the same) or 20 different characters on a page, or a letter or digit
// that is what the PDF says and that no sign looks like.
std::unordered_map<int, char32_t> read_signs(FPDF_DOCUMENT doc, FPDF_PAGE page, FPDF_TEXTPAGE tp, int count,
                                             const Affine& to_display, SignFonts& fonts) {
    constexpr std::size_t kCharactersOfText = 20, kLettersOfWord = 3;
    struct OnPage {
        SignFont* font = nullptr;
        std::set<char32_t> codes;
    };
    struct Character {
        int i;
        char32_t code;   // 0: without a meaning
        SignFont* font;
        signs::Reading reading;
    };
    std::unordered_map<FPDF_FONT, OnPage> on_page;
    std::vector<Character> characters;
    FPDF_PAGEOBJECT object = nullptr;   // the text around the character
    OnPage* used = nullptr;             // its font
    std::u32string word;                // letters and digits of the font side by side
    for (int i = 0; i < count; ++i) {
        const FPDF_PAGEOBJECT own = FPDFText_GetTextObject(tp, i);
        const char32_t cp = FPDFText_GetUnicode(tp, i);
        const bool letter = cp < 0x80 && std::isalnum(static_cast<int>(cp));
        if (own == nullptr || !letter) word.clear();
        if (own == nullptr) continue;
        if (own != object) {
            object = own;
            const FPDF_FONT pdf_font = FPDFTextObj_GetFont(object);
            const OnPage* const before = used;
            used = &on_page[pdf_font];
            if (used != before) word.clear();
            if (used->font == nullptr) used->font = &fonts[font_name(pdf_font)];
        }
        if (letter) word += cp;
        used->font->text |= word.size() >= kLettersOfWord && word.find_first_not_of(word.front()) != word.npos;
        const bool no_code = is_no_character(cp);
        if ((used->font->text && !no_code) || is_space_like(cp) || FPDFText_IsHyphen(tp, i) == 1 ||
            is_part_of_glyph(tp, i, count)) {
            continue;
        }
        if (!signs::is_private(cp)) used->codes.insert(cp);
        used->font->text |= used->codes.size() >= kCharactersOfText;
        characters.push_back({i, no_code && !signs::is_private(cp) ? U'\0' : cp, used->font, {}});
    }

    CharacterPictures pictures(doc, page, tp);
    std::vector<Character> wrong;   // when their font is no font of text
    for (Character& c : characters) {
        FS_MATRIX m{};
        if ((c.font->text && c.code != 0) || !FPDFText_GetMatrix(tp, c.i, &m) || is_rotated(m, to_display)) continue;
        CharacterPictures::Look look = pictures.look(c.i, c.code == 0 && !c.font->text);
        if (c.code == 0) {
            if (!look.seen) continue;
            if (look.whole) c.reading = signs::read(look.picture, 0);
        } else {
            auto known = c.font->seen.find({c.code, look.box});
            if (known == c.font->seen.end()) {
                look = pictures.look(c.i, true);
                if (!look.whole) continue;
                known = c.font->seen.emplace(std::pair{c.code, look.box}, signs::read(look.picture, c.code)).first;
            }
            c.reading = known->second;
        }
        c.font->text |= c.reading.letter;
        if (c.code == 0 || c.reading.sign != 0) wrong.push_back(c);
    }

    std::unordered_map<int, char32_t> signs;
    for (const Character& c : wrong) {
        char32_t sign = c.font->text ? U'\0' : c.reading.sign;
        if (c.code != 0 && sign != 0) {
            // Two signs of a font can have the same code and the same box: each is judged by its own picture.
            const CharacterPictures::Look look = pictures.look(c.i, true);
            sign = look.whole ? signs::read(look.picture, c.code).sign : U'\0';
        }
        if (c.code == 0 || sign != 0) signs.emplace(c.i, sign);
    }
    return signs;
}

}  // namespace

struct PdfDocument::Impl {
    FPDF_DOCUMENT doc = nullptr;
    SignFonts sign_fonts;
    std::set<std::tuple<std::string, char32_t, std::array<int, 4>>> drawn;   // by drawn_characters()
    // Font name -> position in `fonts`, filled while pages are read. Position
    // 0 stands for "unknown font". Fonts are often embedded as subsets named
    // "ABCDEF+Name"; the tag before '+' is dropped so that all subsets of one
    // font share a position.
    std::unordered_map<std::string, std::uint16_t> font_ids;
    std::vector<FontState> fonts = std::vector<FontState>(1);

    std::uint16_t font_id(std::string_view name, bool fixed_pitch_flag, bool italic_flag) {
        if (name.size() > 7 && name[6] == '+') name.remove_prefix(7);
        if (name.empty()) return 0;
        const auto [it, inserted] = font_ids.try_emplace(std::string(name), std::uint16_t{0});
        if (inserted) {
            if (fonts.size() >= 0xFFFF) return 0;   // absurd number of fonts: treat as unknown
            it->second = static_cast<std::uint16_t>(fonts.size());
            FontState& font = fonts.emplace_back();
            font.name = text::sanitize_utf8(name);   // a PDF may store the name in any encoding
            font.italic = italic_flag || name_says_italic(name);
            font.monospace = fixed_pitch_flag || name_says_monospace(name);
        }
        return it->second;
    }

    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    ~Impl() {
        if (doc != nullptr) FPDF_CloseDocument(doc);
    }
};

PdfDocument::PdfDocument(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
PdfDocument::PdfDocument(PdfDocument&&) noexcept = default;
PdfDocument& PdfDocument::operator=(PdfDocument&&) noexcept = default;
PdfDocument::~PdfDocument() = default;

Result<PdfDocument> PdfDocument::open(const std::filesystem::path& path,
                                      const std::string& password) {
    ensure_library();
    auto impl = std::make_unique<Impl>();
    const std::string native = path.string();
    impl->doc = FPDF_LoadDocument(native.c_str(), password.empty() ? nullptr : password.c_str());
    if (impl->doc == nullptr) {
        return fail(std::format("cannot open '{}': {}", native, last_error_text()));
    }
    return PdfDocument(std::move(impl));
}

bool PdfDocument::is_tagged() const {
    return FPDFCatalog_IsTagged(impl_->doc) != 0;
}

int PdfDocument::page_count() const {
    return FPDF_GetPageCount(impl_->doc);
}

DocumentMeta PdfDocument::meta() const {
    DocumentMeta meta;
    meta.title = meta_text(impl_->doc, "Title");
    meta.author = meta_text(impl_->doc, "Author");
    meta.subject = meta_text(impl_->doc, "Subject");
    meta.creator = meta_text(impl_->doc, "Creator");
    meta.producer = meta_text(impl_->doc, "Producer");
    meta.page_count = page_count();
    return meta;
}

std::vector<OutlineEntry> PdfDocument::outline() const {
    std::vector<OutlineEntry> out;
    std::unordered_set<const void*> seen;
    walk_outline(impl_->doc, nullptr, 1, out, seen);
    return out;
}

Result<Image> PdfDocument::render(int index, const Box& region, float scale, bool colour) const {
    const PagePtr page(FPDF_LoadPage(impl_->doc, index));
    if (!page) return fail(std::format("cannot load page {}: {}", index + 1, last_error_text()));
    Image image;
    image.channels = colour ? 3 : 1;
    image.width = std::max(1, static_cast<int>(std::lround(region.width() * scale)));
    image.height = std::max(1, static_cast<int>(std::lround(region.height() * scale)));
    constexpr long long kMaxPixels = 60'000'000;   // about 7700 x 7700
    if (static_cast<long long>(image.width) * image.height > kMaxPixels) {
        return fail(std::format("page {}: the picture to read is too large", index + 1));
    }
    const std::unique_ptr<std::remove_pointer_t<FPDF_BITMAP>, decltype(&FPDFBitmap_Destroy)> bitmap(
        FPDFBitmap_Create(image.width, image.height, 0), &FPDFBitmap_Destroy);
    if (!bitmap) return fail(std::format("page {}: cannot draw the page", index + 1));
    FPDFBitmap_FillRect(bitmap.get(), 0, 0, image.width, image.height, 0xFFFFFFFF);
    // The page at `scale`, moved exactly (to a fraction of a pixel) so that the
    // region starts at the corner of the bitmap: the same picture gives the
    // same pixels wherever it stands on a page.
    // (PDFium applies the page's own turn first: the matrix works in display space.)
    const FS_MATRIX matrix{scale, 0, 0, scale, -region.x0 * scale, -region.y0 * scale};
    const FS_RECTF clip{0, 0, static_cast<float>(image.width), static_cast<float>(image.height)};
    FPDF_RenderPageBitmapWithMatrix(bitmap.get(), page.get(), &matrix, &clip,
                                    colour ? FPDF_PRINTING : (FPDF_GRAYSCALE | FPDF_PRINTING));
    const auto* buffer = static_cast<const std::uint8_t*>(FPDFBitmap_GetBuffer(bitmap.get()));
    const int stride = FPDFBitmap_GetStride(bitmap.get());
    const auto row_bytes = static_cast<std::ptrdiff_t>(image.width) * image.channels;
    image.pixels.resize(static_cast<std::size_t>(row_bytes) * static_cast<std::size_t>(image.height));
    for (int y = 0; y < image.height; ++y) {
        const std::uint8_t* row = buffer + static_cast<std::ptrdiff_t>(y) * stride;
        std::uint8_t* to = image.pixels.data() + static_cast<std::ptrdiff_t>(y) * row_bytes;
        for (int x = 0; x < image.width; ++x) {
            const std::uint8_t* px = row + 4 * x;   // B G R x
            if (colour) {
                to[3 * x] = px[2];
                to[3 * x + 1] = px[1];
                to[3 * x + 2] = px[0];
            } else {
                to[x] = static_cast<std::uint8_t>((29 * px[0] + 150 * px[1] + 77 * px[2]) >> 8);
            }
        }
    }
    return image;
}

Result<std::vector<DrawnCharacter>> PdfDocument::drawn_characters(int index) const {
    const PagePtr page(FPDF_LoadPage(impl_->doc, index));
    const TextPagePtr text_page(page ? FPDFText_LoadPage(page.get()) : nullptr);
    if (!text_page) return fail(std::format("cannot load page {}: {}", index + 1, last_error_text()));
    const FPDF_TEXTPAGE tp = text_page.get();
    CharacterPictures pictures(impl_->doc, page.get(), tp);
    std::vector<DrawnCharacter> characters;
    for (int i = 0; i < FPDFText_CountChars(tp); ++i) {
        const FPDF_PAGEOBJECT object = FPDFText_GetTextObject(tp, i);
        const char32_t cp = FPDFText_GetUnicode(tp, i);
        if (object == nullptr || is_space_like(cp) || FPDFText_IsGenerated(tp, i) == 1) continue;
        DrawnCharacter& c = characters.emplace_back();
        c.font = font_name(FPDFTextObj_GetFont(object));
        if (FPDFText_IsHyphen(tp, i) == 1) {
            c.code = U'-';   // at the end of a line: PDFium marks it with a code of its own
        } else if (!is_no_character(cp) || signs::is_private(cp)) {
            c.code = cp;
        }
        c.box = pictures.look(i, false).box;
        if (impl_->drawn.insert({c.font, c.code, c.box}).second || c.code == 0) {
            const CharacterPictures::Look look = pictures.look(i, true);
            if (look.whole) c.picture = look.picture;
        }
    }
    return characters;
}

// The straight lines of a path object, in display space: its horizontal and vertical segments
// and, for a rectangle, its four edges (stroked) or its long axis (a thin filled bar - the way
// Word and LibreOffice draw table borders). Curves and slanted lines are not rules.
static void collect_rules(FPDF_PAGEOBJECT object, const Affine& to_display, std::vector<Rule>& out) {
    constexpr int kMaxSegments = 600;
    constexpr std::size_t kMaxRules = 20000;
    const int count = FPDFPath_CountSegments(object);
    if (count < 2 || count > kMaxSegments || out.size() >= kMaxRules) return;
    int fill_mode = 0;
    FPDF_BOOL stroke = 0;
    if (!FPDFPath_GetDrawMode(object, &fill_mode, &stroke)) return;
    const bool fill = fill_mode != FPDF_FILLMODE_NONE;
    if (!fill && !stroke) return;
    const auto white = [&](bool fill_colour) {
        unsigned r = 0, g = 0, b = 0, a = 255;
        const bool got = fill_colour ? FPDFPageObj_GetFillColor(object, &r, &g, &b, &a)
                                     : FPDFPageObj_GetStrokeColor(object, &r, &g, &b, &a);
        return got && (a < 16 || (r > 235 && g > 235 && b > 235));
    };
    const bool stroked = stroke && !white(false);
    const bool filled = fill && !white(true);
    if (!stroked && !filled) return;
    float width = 0;
    if (stroked && !FPDFPageObj_GetStrokeWidth(object, &width)) width = 1;
    FS_MATRIX m{1, 0, 0, 1, 0, 0};
    FPDFPageObj_GetMatrix(object, &m);
    // The thickness the matrix gives the stroke.
    const float scale = std::sqrt(std::fabs(m.a * m.d - m.b * m.c));
    const float stroke_width = std::max(width * (scale > 0 ? scale : 1.0f), 0.25f);

    struct Point { float x, y; bool move; bool close; };
    std::vector<Point> points;
    points.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        FPDF_PATHSEGMENT seg = FPDFPath_GetPathSegment(object, i);
        if (seg == nullptr) return;
        const int type = FPDFPathSegment_GetType(seg);
        if (type == FPDF_SEGMENT_BEZIERTO) return;   // a curve: a drawing, not a table
        float x = 0, y = 0;
        if (!FPDFPathSegment_GetPoint(seg, &x, &y)) return;
        float ux = m.a * x + m.c * y + m.e, uy = m.b * x + m.d * y + m.f, dx = 0, dy = 0;
        to_display.apply(ux, uy, dx, dy);
        points.push_back({dx, dy, type == FPDF_SEGMENT_MOVETO, FPDFPathSegment_GetClose(seg) != 0});
    }
    const auto add = [&](float x0, float y0, float x1, float y1, float w) {
        constexpr float kFlat = 0.6f, kMinLength = 3.0f;
        Rule r;
        r.width = w;
        if (std::fabs(y1 - y0) <= kFlat && std::fabs(x1 - x0) >= kMinLength) {
            r.x0 = std::min(x0, x1);
            r.x1 = std::max(x0, x1);
            r.y0 = r.y1 = (y0 + y1) / 2;
        } else if (std::fabs(x1 - x0) <= kFlat && std::fabs(y1 - y0) >= kMinLength) {
            r.y0 = std::min(y0, y1);
            r.y1 = std::max(y0, y1);
            r.x0 = r.x1 = (x0 + x1) / 2;
        } else {
            return;
        }
        out.push_back(r);
    };
    // A rectangle: a closed path of four corners (or five points, the last the first).
    std::size_t n = points.size();
    if (n == 5 && std::fabs(points[4].x - points[0].x) < 0.01f && std::fabs(points[4].y - points[0].y) < 0.01f) --n;
    bool rect = n == 4 && points[0].move;
    for (std::size_t i = 1; rect && i < 4; ++i) rect = !points[i].move;
    if (rect) {
        const bool axis = (std::fabs(points[0].y - points[1].y) < 0.01f && std::fabs(points[1].x - points[2].x) < 0.01f &&
                           std::fabs(points[2].y - points[3].y) < 0.01f && std::fabs(points[3].x - points[0].x) < 0.01f) ||
                          (std::fabs(points[0].x - points[1].x) < 0.01f && std::fabs(points[1].y - points[2].y) < 0.01f &&
                           std::fabs(points[2].x - points[3].x) < 0.01f && std::fabs(points[3].y - points[0].y) < 0.01f);
        if (axis) {
            const float x0 = std::min({points[0].x, points[1].x, points[2].x, points[3].x});
            const float x1 = std::max({points[0].x, points[1].x, points[2].x, points[3].x});
            const float y0 = std::min({points[0].y, points[1].y, points[2].y, points[3].y});
            const float y1 = std::max({points[0].y, points[1].y, points[2].y, points[3].y});
            constexpr float kThin = 2.5f;
            if (filled && !stroked) {
                // A bar: its long axis, as thick as it is thin. A filled block is shading, not a rule.
                if (y1 - y0 <= kThin && x1 - x0 >= 3.0f) add(x0, (y0 + y1) / 2, x1, (y0 + y1) / 2, std::max(y1 - y0, 0.25f));
                else if (x1 - x0 <= kThin && y1 - y0 >= 3.0f) add((x0 + x1) / 2, y0, (x0 + x1) / 2, y1, std::max(x1 - x0, 0.25f));
            } else if (stroked) {
                add(x0, y0, x1, y0, stroke_width);
                add(x0, y1, x1, y1, stroke_width);
                add(x0, y0, x0, y1, stroke_width);
                add(x1, y0, x1, y1, stroke_width);
            }
            return;
        }
    }
    if (!stroked) return;   // a filled shape that is no rectangle is not a line
    for (std::size_t i = 1; i < points.size(); ++i) {
        if (points[i].move) continue;
        add(points[i - 1].x, points[i - 1].y, points[i].x, points[i].y, stroke_width);
    }
    if (points.back().close) {
        std::size_t start = 0;
        for (std::size_t i = points.size(); i-- > 0;) {
            if (points[i].move) { start = i; break; }
        }
        add(points.back().x, points.back().y, points[start].x, points[start].y, stroke_width);
    }
}

std::vector<FontFacts> PdfDocument::fonts() const {
    std::vector<FontFacts> facts(impl_->fonts.size());
    for (std::size_t i = 1; i < facts.size(); ++i) {
        const FontState& font = impl_->fonts[i];
        facts[i].name = font.name;
        facts[i].italic = font.italic;
        facts[i].monospace = font.monospace;
        if (font.samples > 0) facts[i].advance = static_cast<float>(font.sum_advance / font.samples);
    }
    return facts;
}

Result<PageText> PdfDocument::read_page(int index, bool with_tags) const {
    const PagePtr page(FPDF_LoadPage(impl_->doc, index));
    if (!page) {
        return fail(std::format("cannot load page {}: {}", index + 1, last_error_text()));
    }

    PageText out;
    out.index = index;
    out.width = FPDF_GetPageWidthF(page.get());
    out.height = FPDF_GetPageHeightF(page.get());
    out.user_to_display = page_affine(page.get(), out.width, out.height);
    // The size above is the size before /Rotate; a quarter turn swaps it.
    if (std::fabs(out.user_to_display.a) < 0.5f && std::fabs(out.user_to_display.b) > 0.5f) {
        std::swap(out.width, out.height);
    }

    // Picture objects, in display space as the page is drawn (before any turn
    // of the text below): the places where OCR may find text.
    if (with_tags) out.tags = read_tags(page.get());
    const bool tagged = out.tags.present();
    const int objects = FPDFPage_CountObjects(page.get());
    out.objects = static_cast<std::size_t>(std::max(objects, 0));
    for (int i = 0; i < objects; ++i) {
        FPDF_PAGEOBJECT object = FPDFPage_GetObject(page.get(), i);
        const int type = FPDFPageObj_GetType(object);
        if (type != FPDF_PAGEOBJ_IMAGE && type != FPDF_PAGEOBJ_PATH && type != FPDF_PAGEOBJ_FORM &&
            type != FPDF_PAGEOBJ_SHADING) {
            continue;
        }
        float left = 0, bottom = 0, right = 0, top = 0;
        if (!FPDFPageObj_GetBounds(object, &left, &bottom, &right, &top)) continue;
        float xs[2], ys[2];
        out.user_to_display.apply(left, bottom, xs[0], ys[0]);
        out.user_to_display.apply(right, top, xs[1], ys[1]);
        Box box{std::min(xs[0], xs[1]), std::min(ys[0], ys[1]), std::max(xs[0], xs[1]), std::max(ys[0], ys[1])};
        box.x0 = std::max(box.x0, 0.0f);
        box.y0 = std::max(box.y0, 0.0f);
        box.x1 = std::min(box.x1, out.width);
        box.y1 = std::min(box.y1, out.height);
        if (tagged) {
            if (const int mcid = FPDFPageObj_GetMarkedContentID(object); mcid >= 0) {
                out.tags.objects.push_back({mcid, box,
                                            type == FPDF_PAGEOBJ_IMAGE  ? TagObject::Kind::Image
                                            : type == FPDF_PAGEOBJ_FORM ? TagObject::Kind::Form
                                                                        : TagObject::Kind::Path});
            }
        }
        if (type == FPDF_PAGEOBJ_IMAGE) {
            if (box.width() > 1 && box.height() > 1) {
                out.images.push_back(box);
                out.image_keys.push_back(image_key(object));
            }
        } else if (type == FPDF_PAGEOBJ_FORM) {
            if (box.width() > 1 && box.height() > 1) out.forms.push_back(box);
        } else if (box.width() > 0.1f || box.height() > 0.1f) {   // a line has no height, a dot no size
            out.paths.push_back(box);
            if (type == FPDF_PAGEOBJ_PATH) collect_rules(object, out.user_to_display, out.rules);
        }
    }

    const TextPagePtr text_page(FPDFText_LoadPage(page.get()));
    if (!text_page) return out;   // a page without a text layer is not an error
    const FPDF_TEXTPAGE tp = text_page.get();

    const int count = FPDFText_CountChars(tp);
    if (const int quarters = main_text_direction(tp, count, out.user_to_display); quarters != 0) {
        out.user_to_display = then(out.user_to_display, turn(quarters, out.width, out.height));
        out.turned = quarters;
        out.rules.clear();   // found before the turn: tables on a turned page are read by their text alone
    }
    const Affine& to_display = out.user_to_display;
    if (count > 0) out.glyphs.reserve(static_cast<std::size_t>(count));
    const std::vector<bool> hidden = hidden_characters(page.get(), tp, count, to_display);
    const std::unordered_map<int, char32_t> signs =
        read_signs(impl_->doc, page.get(), tp, count, to_display, impl_->sign_fonts);

    // The last character that was kept, for measuring the fonts.
    struct Previous {
        int last_index = -2;      // position in PDFium's list of characters
        std::uint16_t font = 0;
        char32_t cp = 0;
        float origin_x = 0, baseline = 0;
        float em = 0;             // font size along the line, in points
    } previous;

    // Text marked with /ActualText (complex scripts such as Gujarati or Hindi,
    // ligatures): the PDF says what the glyphs of a span mean. Without it the
    // glyphs alone give letters twice or in the wrong order. A span is one mark
    // that the text objects inside it share.
    struct Span {
        FPDF_PAGEOBJECTMARK mark = nullptr;
        std::u32string text;
    };
    std::unordered_map<FPDF_PAGEOBJECT, Span> spans;
    std::unordered_map<FPDF_PAGEOBJECT, ObjectMarks> object_info;   // tagged pages: the marks of each text object
    const auto span_of = [&](int ci) -> const Span* {
        const FPDF_PAGEOBJECT obj = FPDFText_GetTextObject(tp, ci);
        if (obj == nullptr) return nullptr;
        auto [it, fresh] = spans.try_emplace(obj);
        if (fresh) {
            const int marks = FPDFPageObj_CountMarks(obj);
            for (int k = 0; k < marks && it->second.mark == nullptr; ++k) {
                const FPDF_PAGEOBJECTMARK mark = FPDFPageObj_GetMark(obj, static_cast<unsigned long>(k));
                unsigned long bytes = 0;
                if (mark == nullptr ||
                    !FPDFPageObjMark_GetParamBlobValue(mark, "ActualText", nullptr, 0, &bytes) || bytes == 0) {
                    continue;
                }
                std::vector<unsigned char> raw(bytes, 0);
                if (!FPDFPageObjMark_GetParamBlobValue(mark, "ActualText", raw.data(), bytes, &bytes)) continue;
                raw.resize(std::min<std::size_t>(raw.size(), bytes));
                // A PDF text string: UTF-16BE after a byte order mark, else one byte per character.
                std::u32string text;
                if (raw.size() >= 2 && raw[0] == 0xFE && raw[1] == 0xFF) {
                    for (std::size_t u = 2; u + 1 < raw.size(); u += 2) {
                        char32_t c = static_cast<char32_t>(raw[u] << 8 | raw[u + 1]);
                        if (c >= 0xD800 && c <= 0xDBFF && u + 3 < raw.size()) {
                            const char32_t lo = static_cast<char32_t>(raw[u + 2] << 8 | raw[u + 3]);
                            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                                c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
                                u += 2;
                            }
                        }
                        text.push_back(c);
                    }
                } else {
                    for (const unsigned char c : raw) text.push_back(c);
                }
                it->second = {mark, std::move(text)};
            }
        }
        return it->second.mark != nullptr ? &it->second : nullptr;
    };
    // The characters [i, end) of one span: given out as the span's text,
    // spread over the place its glyphs take.
    std::u32string span_text;
    std::unordered_set<FPDF_PAGEOBJECTMARK> said;   // spans given out
    std::size_t span_next = 0;
    int span_end = -1;
    float span_x0 = 0, span_x1 = 0;

    for (int i = 0; i < count; ++i) {
        const int first_index = i;
        char32_t cp = FPDFText_GetUnicode(tp, i);
        if (hidden[static_cast<std::size_t>(i)]) {
            out.skipped_hidden += cp > 0x20 && !is_space_like(cp);
            continue;
        }
        bool from_span = false;
        if (i >= span_end) {
            span_text.clear();
            if (const Span* sp = span_of(i)) {
                int end = i + 1;
                while (end < count) {
                    const Span* next = span_of(end);
                    if (next != nullptr && next->mark == sp->mark) {
                        ++end;
                    } else if (next == nullptr && FPDFText_IsGenerated(tp, end) == 1 && end + 1 < count &&
                               span_of(end + 1) != nullptr && span_of(end + 1)->mark == sp->mark) {
                        ++end;   // a space PDFium put between two glyphs of the span
                    } else {
                        break;
                    }
                }
                // A span already given out (its glyphs drawn again elsewhere, such
                // as a mark set apart): its glyphs say nothing new.
                if (!said.insert(sp->mark).second) {
                    i = end - 1;
                    continue;
                }
                // Only where the span holds something to say instead of its glyphs.
                if (!sp->text.empty()) {
                    span_text = sp->text;
                    span_next = 0;
                    span_end = end;
                    span_x0 = 1e30f;
                    span_x1 = -1e30f;
                    for (int k = i; k < end; ++k) {
                        double l = 0, r = 0, b = 0, t = 0;
                        if (FPDFText_IsGenerated(tp, k) == 1 || !FPDFText_GetCharBox(tp, k, &l, &r, &b, &t)) continue;
                        float xa = 0, ya = 0, xb = 0, yb = 0;
                        to_display.apply(static_cast<float>(l), static_cast<float>(b), xa, ya);
                        to_display.apply(static_cast<float>(r), static_cast<float>(t), xb, yb);
                        span_x0 = std::min({span_x0, xa, xb});
                        span_x1 = std::max({span_x1, xa, xb});
                    }
                }
            }
        }
        if (!span_text.empty() && i < span_end) {
            if (span_next >= span_text.size()) {
                // the rest of the span's glyphs: already said - but a space of the
                // text that the span's words leave out stays a space
                if (is_space_like(cp) && FPDFText_IsGenerated(tp, i) != 1 &&
                    (span_text.empty() || !is_space_like(span_text.back()))) {
                    Glyph space;
                    space.cp = U' ';
                    space.is_space = true;
                    out.glyphs.push_back(space);
                }
                continue;
            }
            // The last character of the span is placed from the last glyph, so
            // that every character of the span is given out once.
            from_span = true;
            cp = span_text[span_next];
        }
        bool from_shape = false;
        if (const auto sign = signs.find(i); sign != signs.end() && !from_span) {
            const bool no_code = is_no_character(cp);
            from_shape = sign->second != 0;
            if (from_shape) {
                ++out.signs[{no_code ? U'\0' : cp, sign->second}];
                cp = sign->second;
            } else if (cp < 0x20 || cp == 0x7F || cp > 0xFFFD) {
                ++out.unread;   // left out below
            }
        }

        // PDFium may report UTF-16 units; join a surrogate pair into one code point.
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < count) {
            const char32_t low = FPDFText_GetUnicode(tp, i + 1);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                ++i;   // geometry of the pair is taken from the low half below
            }
        }
        // A hyphen that ends a line is flagged by PDFium; keep it as a hyphen.
        if (FPDFText_IsHyphen(tp, i) == 1) cp = U'-';

        if (is_space_like(cp)) {
            // A space PDFium adds itself, placed back inside the glyph before it,
            // where the next glyph follows with almost no gap: no space of the
            // text, but a split between glyphs that make one word together
            // (Gujarati, Hindi, an accent set by itself), or a glyph set back to the
            // left (an index below another). A real space leaves a gap of a fifth of the
            // font size - but not always behind an italic f, which leans over the gap.
            if (FPDFText_IsGenerated(tp, i) == 1 && !out.glyphs.empty() && !out.glyphs.back().is_space && i > 0 &&
                i + 1 < count) {
                double l = 0, r = 0, b = 0, t = 0, pl = 0, pr = 0, pb = 0, pt = 0, nl = 0, nr = 0, nb = 0, nt = 0;
                if (FPDFText_GetCharBox(tp, i, &l, &r, &b, &t) && FPDFText_GetCharBox(tp, i - 1, &pl, &pr, &pb, &pt) &&
                    FPDFText_GetCharBox(tp, i + 1, &nl, &nr, &nb, &nt)) {
                    float x = 0, y = 0, px = 0, py = 0, nx = 0, ny = 0;
                    to_display.apply(static_cast<float>(l), static_cast<float>(b), x, y);
                    to_display.apply(static_cast<float>(pr), static_cast<float>(pb), px, py);
                    to_display.apply(static_cast<float>(nl), static_cast<float>(nb), nx, ny);
                    const float size_here = out.glyphs.back().size;
                    const char32_t before = out.glyphs.back().cp;
                    const bool one_word = text::is_indic(before) || is_accent(before) || nx < x;
                    if (one_word && x < px - 0.5f && std::fabs(ny - py) < size_here && nx - px < 0.2f * size_here) continue;
                }
            }
            Glyph space;
            space.cp = U' ';
            space.is_space = true;
            out.glyphs.push_back(space);
            continue;
        }
        // Line breaks are rebuilt from geometry, so PDFium's are dropped, as
        // are other control and zero-width characters.
        if (cp < 0x20 || cp == 0x7F || cp == 0xFFFE || cp == 0xFFFF || is_invisible(cp)) continue;
        if (FPDFText_HasUnicodeMapError(tp, i) == 1 && !from_shape) ++out.unmapped;

        double left = 0, right = 0, bottom = 0, top = 0, origin_x = 0, origin_y = 0;
        const bool has_box = FPDFText_GetCharBox(tp, i, &left, &right, &bottom, &top) != 0;
        const bool has_origin = FPDFText_GetCharOrigin(tp, i, &origin_x, &origin_y) != 0;
        if (!has_box && !has_origin) continue;
        if (!has_box) {
            left = right = origin_x;
            bottom = top = origin_y;
        }
        if (!has_origin) {
            origin_x = left;
            origin_y = bottom;
        }

        // The text matrix gives the real size and direction of the glyph;
        // FPDFText_GetFontSize alone ignores any scaling done by the matrix.
        const float nominal_size = static_cast<float>(FPDFText_GetFontSize(tp, i));
        float size = nominal_size;
        FS_MATRIX m{1, 0, 0, 1, 0, 0};
        if (FPDFText_GetMatrix(tp, i, &m)) {
            const float vertical_scale = std::hypot(m.c, m.d);
            if (vertical_scale > 0) size *= vertical_scale;
            if (is_rotated(m, to_display)) {
                ++out.skipped_rotated;
                continue;
            }
        }

        Glyph g;
        g.cp = cp;
        if (tagged) {
            if (const FPDF_PAGEOBJECT obj = FPDFText_GetTextObject(tp, first_index)) {
                const auto [it, fresh] = object_info.try_emplace(obj);
                if (fresh) it->second = object_marks(obj);
                g.mcid = it->second.mcid;
                g.artifact = it->second.artifact;
            }
        }
        const auto fl = [](double v) { return static_cast<float>(v); };
        float xs[4], ys[4];
        to_display.apply(fl(left), fl(bottom), xs[0], ys[0]);
        to_display.apply(fl(right), fl(bottom), xs[1], ys[1]);
        to_display.apply(fl(left), fl(top), xs[2], ys[2]);
        to_display.apply(fl(right), fl(top), xs[3], ys[3]);
        g.x0 = std::min({xs[0], xs[1], xs[2], xs[3]});
        g.x1 = std::max({xs[0], xs[1], xs[2], xs[3]});
        g.y0 = std::min({ys[0], ys[1], ys[2], ys[3]});
        g.y1 = std::max({ys[0], ys[1], ys[2], ys[3]});
        to_display.apply(fl(origin_x), fl(origin_y), g.origin_x, g.baseline);
        g.size = size > 0.01f ? size : std::max(1.0f, (g.y1 - g.y0) * 1.4f);
        if (from_span) {
            g.span = true;
            // The span's characters share its width, one after the other.
            const float n = static_cast<float>(span_text.size());
            const float w = span_x1 > span_x0 ? (span_x1 - span_x0) / n : 0.0f;
            g.x0 = span_x0 + w * static_cast<float>(span_next);
            g.x1 = g.x0 + w;
            g.origin_x = g.x0;
            ++span_next;
            // The rest of the span's characters follow at once.
            while (span_next < span_text.size()) {
                Glyph more = g;
                more.cp = span_text[span_next];
                more.x0 = span_x0 + w * static_cast<float>(span_next);
                more.x1 = more.x0 + w;
                more.origin_x = more.x0;
                if (is_space_like(more.cp)) {
                    Glyph space;
                    space.cp = U' ';
                    space.is_space = true;
                    out.glyphs.push_back(g);
                    g = space;
                    ++span_next;
                    continue;
                }
                out.glyphs.push_back(g);
                g = more;
                ++span_next;
            }
        }

        char font_name[160] = {};
        int font_flags = 0;
        const unsigned long name_bytes =
            FPDFText_GetFontInfo(tp, i, font_name, sizeof font_name, &font_flags);
        constexpr int kForceBold = 1 << 18;   // PDF font descriptor flag, bit 19
        const std::string_view name =
            (name_bytes > 0 && name_bytes <= sizeof font_name) ? std::string_view(font_name)
                                                               : std::string_view{};
        g.bold = FPDFText_GetFontWeight(tp, i) >= 600 || (font_flags & kForceBold) != 0 ||
                 name_says_bold(name);
        constexpr int kFixedPitch = 1 << 0;   // PDF font descriptor flag, bit 1
        constexpr int kItalic = 1 << 6;       // PDF font descriptor flag, bit 7
        g.font = impl_->font_id(name, (font_flags & kFixedPitch) != 0, (font_flags & kItalic) != 0);
        {
            unsigned int r = 0, gr = 0, b = 0, a = 0;
            if (FPDFText_GetFillColor(tp, i, &r, &gr, &b, &a) != 0) g.color = ((r & 255u) << 16) | ((gr & 255u) << 8) | (b & 255u);
        }

        // Measure the font until it is clear whether it is monospace: when
        // this character directly follows the previous one, on the same line
        // and in the same font, the pen moved by the width of the previous one.
        const float horizontal_scale = std::hypot(m.a, m.b);
        const float em = nominal_size * (horizontal_scale > 0 ? horizontal_scale : 1.0f);
        if (g.font != 0 && previous.font == g.font && previous.last_index + 1 == first_index &&
            previous.em > 0.01f && std::fabs(g.baseline - previous.baseline) < 0.05f * previous.em) {
            FontState& font = impl_->fonts[g.font];
            if (!font.decided) font.measure(previous.cp, (g.origin_x - previous.origin_x) / previous.em);
        }
        previous = {i, g.font, cp, g.origin_x, g.baseline, em};

        out.glyphs.push_back(g);
    }
    read_links(impl_->doc, page.get(), out);
    return out;
}

}  // namespace htpd
