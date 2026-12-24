// The tables of unicode.cpp. Their values are in unicode_tables.cpp, made by scripts/make_unicode.py.
#pragma once

#include <cstdint>
#include <span>

namespace htpd::unicode::tables {

struct Range { char32_t first, last; };
struct LowerRun { char32_t first, last; std::int32_t step, add; };      // every `step`-th character: its small letter is `add` further
struct ClassRange { char32_t first, last; std::uint8_t combining; };    // marks: the order they are written in
struct Parts { char32_t character; std::uint16_t start, size; };        // what it is made of: kPool[start ...]
struct Pair { char32_t first, second, made; };                          // two characters that make one

extern const std::span<const Range> kWord, kSpace, kMark, kPunctuation, kControl;
extern const std::span<const Range> kCased, kSkipped;                   // for the "Σ" at the end of a word
extern const std::span<const LowerRun> kLower;
extern const std::span<const ClassRange> kClass;
extern const std::span<const Parts> kCanonical, kCompatible;            // sorted by character
extern const std::span<const char32_t> kPool;
extern const std::span<const Pair> kPair;                               // sorted by first, second
extern const std::uint64_t kChecksum;                                   // over what Python says about every character

}  // namespace htpd::unicode::tables
