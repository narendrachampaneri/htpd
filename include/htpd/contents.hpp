// HTPD - lists of contents that the document prints itself: a table of
// contents, a list of figures or of tables ("2.1 Supply . . . . . . . 12").
//
// An AI that gets the whole text (the Markdown form) needs no such list: every
// title stands again at its place, with its page. The dots between a title and
// its page number alone can cost more tokens than a chapter. So the list is
// left out - but only the entries of which it is certain that they stand below:
//
//   - the title of the entry is a heading of the text, or the caption of a
//     figure or a table (spaces, signs and capitals do not matter), and
//   - its page number fits: the distance between the printed number and the
//     page of the PDF is the same for the entries of the list. (A table of
//     registers with their addresses has titles and numbers, too, but no such
//     distance.)
//
// Every other entry stays, and so does a list with less than half of its
// entries found. In a list that stays, the dots become one space.
#pragma once

#include <cstddef>
#include <vector>

#include "htpd/types.hpp"

namespace htpd {

// Takes these lists out of the paragraphs of the sections. Where one stood, a
// paragraph of the kind Note says so. Returns how many entries were left out.
std::size_t leave_out_printed_lists(std::vector<Section>& sections);

}  // namespace htpd
