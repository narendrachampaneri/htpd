// The network of signs.hpp. Its values are in signs_net.cpp, made by model/train_signs.py.
#pragma once

#include <cstddef>
#include <span>
#include <string_view>

namespace htpd::signs::net {

struct Layer {
    std::size_t inputs, outputs;
    float scale, last_scale;   // a weight is its stored byte times `scale`; the last row has a scale of its own
};

extern const Layer kLayers[4];
extern const std::span<const char* const> kWeights;        // base 64, layer after layer, row after row
extern const std::u32string_view kCharacters;              // what each output stands for; one more: any other character
extern const std::span<const std::u32string_view> kSame;   // drawn the same: the first one stands for all of them

}  // namespace htpd::signs::net
