// HTPD - words broken at the end of a line.
//
// "inter-" at the end of a line and "rupt" at the start of the next one can be the word "interrupt", broken because
// the line was full, or two words that always have a hyphen between them ("well-" / "known"). The two lines do not
// tell. The rest of the document often does: when "interrupt" stands whole in a line, and "inter-rupt" stands in
// none, the hyphen belongs to the end of the line and is left out. In every other case it stays, so that no
// character is lost.
#pragma once

#include <string>
#include <string_view>
#include <unordered_set>

namespace htpd {

// The words that stand whole in the lines of a document.
class WholeWords {
public:
    void add(std::string_view line);

    // Whether `line` goes on with the word at the end of `before`, whose hyphen is only that of the end of the line.
    bool is_broken(std::string_view before, std::string_view line) const;

private:
    std::unordered_set<std::string> words_;   // in lower case; also "well-known", two words with a hyphen inside a line
};

}  // namespace htpd
