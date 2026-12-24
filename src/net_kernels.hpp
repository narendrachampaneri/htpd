// The sums of the search network, written once (net_kernels.inc) and built for several processors: with AVX-512, with
// AVX2 and FMA, and plain (every other processor, also Arm). The best one for this computer is chosen when it runs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace htpd::net {

struct Kernels {
    std::string_view name;
    std::size_t panel;   // so many outputs of a product are computed side by side

    // y[r][j] = start[r][j] + x[r][0] * w[0][j] + x[r][1] * w[1][j] + ...   for `rows` rows and one panel of outputs j.
    // The steps are the distances between two rows, in numbers (0: every row starts with the same numbers).
    void (*product)(const float* x, std::size_t x_step, std::size_t rows, std::size_t inputs, const float* w, std::size_t w_step,
                    const float* start, std::size_t start_step, float* y, std::size_t y_step);
    // Weights in one byte each, times the step of their output: a panel for `product`, whose w_step is `panel`.
    void (*unpack)(const std::int8_t* weights, const float* steps, std::size_t inputs, float* w);
    // Each of the `n` numbers of a row becomes its share: e^(factor * x) / sum. The numbers behind them, up to a full panel, become 0.
    void (*shares)(float* row, std::size_t n, float factor);
    void (*gelu)(float* x, std::size_t n);
    // x + y, then mean 0 and variance 1, then times `scale`, plus `shift`.
    void (*add_and_norm)(float* x, const float* y, std::size_t n, const float* scale, const float* shift);
    void (*add_scaled)(float* to, const std::int8_t* row, float step, std::size_t n);   // to += row * step
    float (*dot)(const float* a, const float* b, std::size_t n);

    // The same product with whole numbers of 16 bits, where the processor does more of them at once than of the others;
    // else all three are nullptr. The inputs go in pairs: w has x[0] and x[1] of each output side by side, then x[2] and x[3].
    // to_whole: the row becomes whole numbers from -most to most; returns what one of them stands for.
    float (*to_whole)(const float* x, std::size_t n, float most, std::int16_t* out);
    void (*widen)(const std::int8_t* weights, std::size_t n, std::int16_t* w);
    // y[r][j] = bias[j] + (sum of x[r][i] * w[i][j]) * x_steps[r] * w_steps[j]
    void (*whole_product)(const std::int16_t* x, std::size_t x_step, const float* x_steps, std::size_t rows, std::size_t inputs, const std::int16_t* w,
                          const float* w_steps, const float* bias, float* y, std::size_t y_step);
};

std::span<const Kernels* const> kernels();   // those that this computer can run, the fastest first

}  // namespace htpd::net
