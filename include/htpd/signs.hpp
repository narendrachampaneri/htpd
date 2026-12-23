// HTPD - step 1a: signs whose code in the PDF is wrong or missing.
//
// Many scientific PDFs print signs such as ± ° μ ≤ with fonts of their own and store them as "6", as "m", or
// without a code: a person sees the sign, a program reads something else. What the character looks like tells
// what it is. A small network says which characters a picture can show, and rules decide whether that is enough
// to write something else than the PDF says.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace htpd::signs {

// What a character looks like: its ink, 0 to 255, in a square of 1.24 font sizes that begins 0.12 font sizes to the
// left of the point where the character starts and reaches 0.92 above the baseline. Rows from the top.
inline constexpr int kSide = 24;
inline constexpr float kSpan = 1.24f, kLeft = 0.12f, kAbove = 0.92f;
using Picture = std::array<std::uint8_t, kSide * kSide>;

// The signs that may be written in the place of what the PDF says.
inline constexpr std::u32string_view kSigns =
    U"()*+<=>[]~°±·×÷†‡•′″←↑→↓∂∇∈−√∝∞∫≈≠≡≤≥⟨⟩αβγδεζηθικλμξπρστυφχψωΓΔΘΛΞΠΣΦΨΩ";

// How likely a picture shows each character that the network knows, together 1 (0: any other character). Made by
// model/train_signs.py, which writes src/signs_net.cpp.
using Likely = std::vector<std::pair<char32_t, float>>;
Likely look(const Picture& picture);

struct Reading {
    char32_t sign = 0;     // the sign it shows, when that is certain and not what the PDF says; else 0
    bool letter = false;   // it shows the letter or digit that the PDF says (any, when the PDF has no code for it)
};

// Such a code means something in its own font only: a sign, an icon, a part of a bracket.
constexpr bool is_private(char32_t c) { return c >= 0xE000 && c <= 0xF8FF; }

// `claimed`: the character that the PDF says it is, 0 when it has no code for it.
Reading judge(const Likely& likely, char32_t claimed);

inline Reading read(const Picture& picture, char32_t claimed) { return judge(look(picture), claimed); }

}  // namespace htpd::signs
