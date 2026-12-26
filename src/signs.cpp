#include "htpd/signs.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>

#include "signs_net.hpp"

namespace htpd::signs {

namespace {

// ---- The network: two layers of windows over the picture, then two that weigh all of it.

// Rows are filled up to whole blocks: the compiler then adds several numbers at once.
constexpr std::size_t kBlock = 8;

struct Weights {
    std::size_t inputs = 0, width = 0;
    std::vector<float> values;   // one row per input, and a last row that is always added

    const float* row(std::size_t input) const { return values.data() + input * width; }
};

std::array<Weights, 4> load() {
    std::array<int, 128> digits{};   // of base 64
    for (int i = 0; i < 64; ++i) {
        digits[static_cast<std::size_t>("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"[i])] = i;
    }
    std::vector<std::int8_t> bytes;   // four characters for three weights
    for (const std::string_view line : net::kWeights) {
        for (std::size_t i = 0; i + 3 < line.size(); i += 4) {
            int bits = 0;
            for (std::size_t k = 0; k < 4; ++k) bits = bits << 6 | digits[static_cast<std::size_t>(line[i + k])];
            for (const int shift : {16, 8, 0}) bytes.push_back(static_cast<std::int8_t>(bits >> shift & 255));
        }
    }
    std::array<Weights, 4> layers;
    auto next = bytes.begin();
    for (std::size_t k = 0; k < layers.size(); ++k) {
        const net::Layer& stored = net::kLayers[k];
        Weights& w = layers[k];
        w.inputs = stored.inputs;
        w.width = (stored.outputs + kBlock - 1) / kBlock * kBlock;
        w.values.resize((w.inputs + 1) * w.width);
        for (std::size_t input = 0; input <= w.inputs; ++input) {
            const float scale = input < w.inputs ? stored.scale : stored.last_scale;
            float* row = w.values.data() + input * w.width;
            for (std::size_t o = 0; o < stored.outputs; ++o) row[o] = scale * *next++;
        }
    }
    return layers;
}

// The inputs that are not 0, each with its row of weights.
using Terms = std::vector<std::pair<float, const float*>>;

// Appends the last row and all terms, summed up.
void append_sum(std::vector<float>& out, Terms& terms, const Weights& w) {
    out.insert(out.end(), w.row(w.inputs), w.row(w.inputs) + w.width);
    float* sum = out.data() + out.size() - w.width;
    while (terms.size() % 4 != 0) terms.emplace_back(0.0f, w.row(0));
    for (std::size_t t = 0; t < terms.size(); t += 4) {
        const auto [a, p] = terms[t];
        const auto [b, q] = terms[t + 1];
        const auto [c, r] = terms[t + 2];
        const auto [d, s] = terms[t + 3];
        for (std::size_t begin = 0; begin < w.width; begin += kBlock) {
            float block[kBlock];
            for (std::size_t o = 0; o < kBlock; ++o) {
                block[o] = sum[begin + o] + a * p[begin + o] + b * q[begin + o] + c * r[begin + o] + d * s[begin + o];
            }
            std::ranges::copy(block, sum + begin);
        }
    }
    terms.clear();
}

// Every second place of a square is looked at through a window of `window` x `window` places.
std::vector<float> through_windows(const std::vector<float>& in, int side, int window, const Weights& w) {
    const std::size_t depth = w.inputs / static_cast<std::size_t>(window * window);
    const std::size_t in_width = in.size() / static_cast<std::size_t>(side * side);
    std::vector<float> out;
    Terms terms;
    for (int y = 0; y < side; y += 2) {
        for (int x = 0; x < side; x += 2) {
            for (int v = 0; v < window; ++v) {
                for (int u = 0; u < window; ++u) {
                    const int row = y + v - window / 2, column = x + u - window / 2;
                    if (row < 0 || column < 0 || row >= side || column >= side) continue;
                    const float* place = in.data() + static_cast<std::size_t>(row * side + column) * in_width;
                    const std::size_t input = static_cast<std::size_t>(v * window + u) * depth;
                    for (std::size_t d = 0; d < depth; ++d) {
                        if (place[d] != 0) terms.emplace_back(place[d], w.row(input + d));
                    }
                }
            }
            append_sum(out, terms, w);
        }
    }
    return out;
}

std::vector<float> weighed(const std::vector<float>& in, const Weights& w) {
    std::vector<float> out;
    Terms terms;
    for (std::size_t i = 0; i < w.inputs; ++i) {
        if (in[i] != 0) terms.emplace_back(in[i], w.row(i));
    }
    append_sum(out, terms, w);
    return out;
}

// ---- The rules.

// How certain a sign must be: in the place of another character, and where the PDF has no code.
constexpr float kSure = 0.8f, kSureWithoutCode = 0.6f;
// The character that the PDF says must be this unlikely.
constexpr float kImpossible = 0.02f;

// Characters that look nearly the same in one font or another: none is ever changed into the other.
constexpr std::u32string_view kAlike[] = {
    U"lI|1ıi![]", U"O0oQ°", U"-−—_~", U"'’‘′`´,", U"\"”“″", U"·•.", U"Cc(", U"Xx×", U"Xχ", U"Kκ", U"tτ", U"<‹", U"⟨<",
    U"⟩>", U">›", U"υv", U"wω", U"Yyγ", U"nη", U"Φφ", U"Θθ", U"∈ε", U"βB",
};

// Signs of one kind: it is enough to be sure that it is one of them, when a good part of that is the sign itself.
constexpr std::u32string_view kKinds[] = {U"-−—", U"′’'‘´`"};
constexpr float kGoodPart = 0.3f;

// What may be written of the font Symbol, from its code 0x20 on ("." for the rest). Many wrong codes come from it: it
// has Greek letters under the codes of Latin ones, and Word stores its characters under private codes, U+F000 and the
// code in the font. Such a character needs little to be believed.
constexpr std::u32string_view kSymbol =
    U"........()*+.−..............<=>."
    U"....Δ.ΦΓ....Λ...ΠΘ.Σ...ΩΞΨ.[.].."
    U".αβχδεφγηι.κλμν.πθρστυ.ωξψζ...~."
    U"................................"
    U"..′≤.∞......←↑→↓°±″≥×∝∂•÷≠≡≈...."
    U"..............∈..∇...Π√·........"
    U".⟨...Σ...........⟩∫.............";
constexpr float kLikelyInSymbol = 0.25f;

// The character that stands for `c` in the network.
char32_t stands_for(char32_t c) {
    for (const std::u32string_view group : net::kSame) {
        if (group.contains(c)) return group.front();
    }
    return c;
}

// `c` and all that look nearly the same.
std::u32string alike(char32_t c) {
    std::u32string all(1, c);
    for (const std::u32string_view group : kAlike) {
        if (group.contains(c)) all += group;
    }
    return all;
}

bool is_latin(char32_t c) { return (c >= U'A' && c <= U'Z') || (c >= U'a' && c <= U'z'); }

// A letter or digit that no sign looks like.
bool is_clear_letter(char32_t c) {
    return (is_latin(c) || (c >= U'0' && c <= U'9')) && alike(c).find_first_of(kSigns) == std::u32string::npos;
}

// The sign that the font Symbol has under the code of a Latin letter or under a private code, 0 for none.
char32_t in_symbol(char32_t claimed) {
    const char32_t code = claimed >= 0xF020 && claimed < 0xF020 + kSymbol.size() ? claimed - 0xF000 : claimed;
    if (code == claimed && !is_latin(claimed)) return 0;
    const char32_t sign = kSymbol[code - 0x20];
    return sign == U'.' ? U'\0' : sign;
}

}  // namespace

Likely look(const Picture& picture) {
    static const std::array<Weights, 4> layers = load();
    const auto positive = [](std::vector<float> values) {
        for (float& value : values) value = std::max(value, 0.0f);
        return values;
    };
    std::vector<float> values(picture.begin(), picture.end());
    for (float& value : values) value /= 255.0f;
    values = positive(through_windows(values, kSide, 5, layers[0]));
    values = positive(through_windows(values, kSide / 2, 3, layers[1]));
    values = positive(weighed(values, layers[2]));
    values = weighed(values, layers[3]);
    values.resize(net::kLayers[3].outputs);
    const float most = std::ranges::max(values);
    float sum = 0;
    for (float& value : values) sum += value = std::exp(value - most);
    Likely likely;
    for (std::size_t o = 0; o < values.size(); ++o) {
        likely.emplace_back(o < net::kCharacters.size() ? net::kCharacters[o] : U'\0', values[o] / sum);
    }
    return likely;
}

Reading judge(const Likely& likely, char32_t claimed) {
    const auto share = [&](std::u32string_view characters) {
        float sum = 0;
        for (const auto& [character, p] : likely) sum += characters.contains(character) ? p : 0.0f;
        return sum;
    };
    const auto less_likely = [](const auto& a, const auto& b) { return a.second < b.second; };

    // The sign that Symbol has under this code, when the picture can show it.
    const auto from_symbol = [&] {
        const char32_t sign = in_symbol(claimed), stands = stands_for(sign);
        return sign != 0 && share({&stands, 1}) >= kLikelyInSymbol ? sign : U'\0';
    };

    Reading reading;
    float as_claimed = 0;
    if (claimed == 0) {
        const auto [character, p] = *std::ranges::max_element(likely, less_likely);
        reading.letter = p > 0.5f && is_clear_letter(character);
    } else if (is_private(claimed)) {
        reading.sign = from_symbol();
        return reading;
    } else {
        const char32_t known = stands_for(claimed);
        if (std::ranges::none_of(likely, [&](const auto& l) { return l.first == known; })) return reading;   // the PDF is believed
        std::u32string as_said = alike(known);
        if (known >= U'a' && known <= U'z') as_said += known - U'a' + U'A';   // in small capitals
        as_claimed = share(as_said);
        reading.letter = as_claimed > 0.5f && is_clear_letter(known);
        if (as_claimed > kImpossible) return reading;
        if (const char32_t sign = from_symbol(); sign != 0) {
            reading.sign = sign;
            return reading;
        }
    }
    float best = 0;
    char32_t sign = 0;
    for (const auto& [character, p] : likely) {
        if (p > best && kSigns.contains(character)) {
            best = p;
            sign = character;
        }
    }
    float certain = best;
    for (const std::u32string_view kind : kKinds) {
        if (kind.contains(sign)) certain = share(kind);
    }
    if (best >= kGoodPart && certain >= (claimed == 0 ? kSureWithoutCode : kSure)) reading.sign = sign;
    return reading;
}

}  // namespace htpd::signs
