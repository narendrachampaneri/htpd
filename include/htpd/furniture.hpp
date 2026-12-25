// HTPD - page furniture: running headers, footers and page numbers.
//
// These repeat on every page and carry no content, so they are removed from
// the text. Nothing is removed silently: the report lists what was removed.
//
// A line is only treated as furniture when ALL of this holds:
//   - it lies in the top or bottom band of the page,
//   - lines sit at that same distance from the page edge on a large share
//     of the pages (a "slot") - or, when they stand on right pages only or on
//     left pages only, on more than half of those,
//   - nothing but other furniture lies between the slot and the page edge,
//   - the lines of the slot repeat: either the same text (digits ignored) on
//     most pages, or the same first/last two words ("... | Page 12"), or a
//     page number at their start or end ("6 CHAPTER 3. RESULTS", "iv CONTENTS"),
//   - it is set apart from the text body: a line closer than 2.5 of its font
//     sizes to the next line of the body (further in) is content - a heading
//     or a table header row right below the running header - unless it holds
//     the number of its page or stands on almost every page (the very same
//     words: on two thirds of ten pages or more).
// Further in than the band, only the outermost row of a page is a candidate, and
// it must show more: numbers that grow with the pages, the very same words at one
// height on most pages, or a row that is known from the other pages. The head of a
// table that stands at the top of every page is put back.
//
// A document of two or three pages needs the line on every page. An empty page
// that shows only its running header (the back of a chapter page in a book)
// does not count against the header.
// Text that merely repeats at the top of some pages - a table header on
// continuation pages, a sub-heading such as "Synopsis" - fails these tests
// and stays in the text.
#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "htpd/styles.hpp"
#include "htpd/types.hpp"

namespace htpd {

struct FurnitureOptions {
    // Only lines inside the top or bottom band of the page are candidates.
    // The band is this fraction of the page height.
    double band = 0.09;
    // A text counts as repeating when it is found on at least this many pages.
    std::size_t min_pages = 3;
    // The style sheet and the producer of the document (styles.hpp), or null / unknown.
    // A small style that sits in the band on nearly every page is page furniture even
    // when its text changes from page to page. Chrome prints a date and the title above
    // and an address and "n/N" below every page: those are taken out also in a short
    // document, where nothing repeats three times.
    const StyleSheet* styles = nullptr;
    Producer producer = Producer::Unknown;
};

// What was removed from one position (slot) of the page.
struct FurniturePattern {
    std::string sample;         // text of the first line that was removed
    std::size_t pages = 0;      // number of pages it was removed from
    std::size_t variants = 1;   // number of different texts (digits ignored)
    bool top = true;            // header (true) or footer (false)
    // The removed text on each page, by page index ("" where none): a running
    // header that names the chapter tells where a chapter starts.
    std::vector<std::string> page_text;
};

struct FurnitureReport {
    std::size_t removed_lines = 0;
    std::vector<FurniturePattern> patterns;
};

// `pages[i]` holds the lines of page i; `page_heights[i]` its height.
FurnitureReport remove_furniture(std::vector<std::vector<Line>>& pages,
                                 std::span<const float> page_heights,
                                 const FurnitureOptions& options = {});

// The comparison key of a header/footer line: lower case, every run of
// digits replaced by '#', so "Page 12" and "Page 13" are the same pattern.
std::string furniture_key(std::string_view text);

}  // namespace htpd
