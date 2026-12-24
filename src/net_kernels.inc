// The body of net_kernels.cpp, included once for each kind of processor. Before it: HTPD_NAME, HTPD_TARGET (what the
// compiler may use), HTPD_FLOATS (numbers in one register), HTPD_ROWS (rows of a product at once) and, where the processor
// has an instruction for it, HTPD_WIDEN (so many bytes from an address as whole numbers) and HTPD_PAIRS (the products of
// whole numbers of 16 bits, summed in pairs and added). With HTPD_PAIRS come HTPD_PAIR, HTPD_WIDEN16 and HTPD_NARROW.

#define HTPD_FN HTPD_TARGET static
#define HTPD_IN __attribute__((always_inline)) HTPD_TARGET static inline

namespace HTPD_NAME {

constexpr std::size_t kN = HTPD_FLOATS;
typedef float V __attribute__((vector_size(4 * HTPD_FLOATS)));
typedef std::int32_t I __attribute__((vector_size(4 * HTPD_FLOATS)));
typedef float Anywhere __attribute__((vector_size(4 * HTPD_FLOATS), aligned(4), may_alias));

HTPD_IN V load(const float* p) { return *reinterpret_cast<const Anywhere*>(p); }
HTPD_IN void store(float* p, V v) { *reinterpret_cast<Anywhere*>(p) = v; }
HTPD_IN V all(float x) { return x - V{}; }
HTPD_IN V larger(V a, V b) { return a > b ? a : b; }
HTPD_IN float sum_of(V v) {
    float s = 0;
    for (std::size_t i = 0; i < kN; ++i) s += v[i];
    return s;
}

// R rows of x times one panel of weights (two registers wide).
template <int R>
HTPD_FN void block(const float* x, std::size_t x_step, std::size_t inputs, const float* w, std::size_t w_step, const float* start,
                   std::size_t start_step, float* y, std::size_t y_step) {
#define HTPD_EACH(DO) DO(0) DO(1) DO(2) DO(3) DO(4) DO(5) DO(6) DO(7) DO(8) DO(9) DO(10) DO(11)
#define HTPD_BEGIN(r)                                                   \
    const std::size_t at##r = r < R ? r : 0;                            \
    const float* const x##r = x + at##r * x_step;                       \
    V a##r = load(start + at##r * start_step), b##r = load(start + at##r * start_step + kN);
#define HTPD_STEP(r) if constexpr (r < R) { const V s = all(x##r[i]); a##r += s * p; b##r += s * q; }
#define HTPD_END(r) if constexpr (r < R) { store(y + r * y_step, a##r); store(y + r * y_step + kN, b##r); }
    HTPD_EACH(HTPD_BEGIN)
    for (std::size_t i = 0; i < inputs; ++i, w += w_step) {
        const V p = load(w), q = load(w + kN);
        HTPD_EACH(HTPD_STEP)
    }
    HTPD_EACH(HTPD_END)
#undef HTPD_EACH
#undef HTPD_BEGIN
#undef HTPD_STEP
#undef HTPD_END
}

HTPD_FN void product(const float* x, std::size_t x_step, std::size_t rows, std::size_t inputs, const float* w, std::size_t w_step,
                     const float* start, std::size_t start_step, float* y, std::size_t y_step) {
    using Block = void (*)(const float*, std::size_t, std::size_t, const float*, std::size_t, const float*, std::size_t, float*, std::size_t);
    static constexpr Block kRest[] = {nullptr,  block<1>, block<2>, block<3>, block<4>,  block<5>, block<6>,
                                      block<7>, block<8>, block<9>, block<10>, block<11>, block<12>};
    for (; rows >= HTPD_ROWS; rows -= HTPD_ROWS, x += HTPD_ROWS * x_step, y += HTPD_ROWS * y_step, start += HTPD_ROWS * start_step) {
        block<HTPD_ROWS>(x, x_step, inputs, w, w_step, start, start_step, y, y_step);
    }
    if (rows > 0) kRest[rows](x, x_step, inputs, w, w_step, start, start_step, y, y_step);
}

// e^x for x <= 0, to seven digits: 2^n times a polynomial of the rest.
HTPD_IN V power_of_e(V x) {
    constexpr float kRound = 12582912.0f;   // 1.5 * 2^23: a number of this size has no place for a fraction
    x = larger(x, all(-86.0f));
    const V t = x * 1.44269504f + kRound;
    const V n = t - kRound;
    const V r = x - n * 0.693359375f + n * 2.12194440e-4f;
    V p = all(1.9875691500e-4f);
    p = p * r + 1.3981999507e-3f;
    p = p * r + 8.3334519073e-3f;
    p = p * r + 4.1665795894e-2f;
    p = p * r + 1.6666665459e-1f;
    p = p * r + 5.0000001201e-1f;
    p = p * r * r + r + 1.0f;
    return reinterpret_cast<V>(reinterpret_cast<I>(p) + ((reinterpret_cast<I>(t) - reinterpret_cast<I>(all(kRound))) << 23));
}

HTPD_FN void shares(float* row, std::size_t n, float factor) {
    const std::size_t full = (n + 2 * kN - 1) / (2 * kN) * (2 * kN);
    for (std::size_t i = n; i < full; ++i) row[i] = -1e30f;
    V top = load(row);
    for (std::size_t i = kN; i < full; i += kN) top = larger(top, load(row + i));
    float highest = top[0];
    for (std::size_t i = 1; i < kN; ++i) highest = top[i] > highest ? top[i] : highest;
    V sum{};
    for (std::size_t i = 0; i < full; i += kN) {
        const V e = power_of_e((load(row + i) - highest) * factor);
        store(row + i, e);
        sum += e;
    }
    for (std::size_t i = n; i < full; ++i) row[i] = 0;
    const V share = all(1.0f / sum_of(sum));
    for (std::size_t i = 0; i < full; i += kN) store(row + i, load(row + i) * share);
}

// x times the share of the bell curve below x. The curve: Abramowitz and Stegun 7.1.26, right to 1.5e-7.
HTPD_IN V gelu_of(V x) {
    const V z = larger(x, -x);
    const V t = 1.0f / (1.0f + z * (0.3275911f * 0.70710678f));
    V p = all(1.061405429f);
    p = p * t - 1.453152027f;
    p = p * t + 1.421413741f;
    p = p * t - 0.284496736f;
    p = p * t + 0.254829592f;
    const V tail = 0.5f * x * p * t * power_of_e(z * z * -0.5f);
    return x > 0.0f ? x - tail : tail;
}

HTPD_FN void gelu(float* x, std::size_t n) {
    std::size_t i = 0;
    for (; i + kN <= n; i += kN) store(x + i, gelu_of(load(x + i)));
    for (; i < n; ++i) x[i] = gelu_of(all(x[i]))[0];
}

HTPD_FN void add_and_norm(float* x, const float* y, std::size_t n, const float* scale, const float* shift) {
    const std::size_t full = n / kN * kN;
    V sum{};
    float rest = 0;
    for (std::size_t i = 0; i < full; i += kN) {
        const V s = load(x + i) + load(y + i);
        store(x + i, s);
        sum += s;
    }
    for (std::size_t i = full; i < n; ++i) rest += x[i] += y[i];
    const float mean = (sum_of(sum) + rest) / static_cast<float>(n);
    sum = V{};
    rest = 0;
    for (std::size_t i = 0; i < full; i += kN) {
        const V d = load(x + i) - mean;
        sum += d * d;
    }
    for (std::size_t i = full; i < n; ++i) rest += (x[i] - mean) * (x[i] - mean);
    const float one = 1.0f / __builtin_sqrtf((sum_of(sum) + rest) / static_cast<float>(n) + 1e-12f);
    for (std::size_t i = 0; i < full; i += kN) store(x + i, (load(x + i) - mean) * one * load(scale + i) + load(shift + i));
    for (std::size_t i = full; i < n; ++i) x[i] = (x[i] - mean) * one * scale[i] + shift[i];
}

#ifdef HTPD_WIDEN
HTPD_IN V load_bytes(const std::int8_t* p) { return __builtin_convertvector(reinterpret_cast<I>(HTPD_WIDEN(p)), V); }
#else
// In steps of twice the size: GCC would do a longer one number by number.
HTPD_IN V load_bytes(const std::int8_t* p) {
    typedef std::int8_t B __attribute__((vector_size(HTPD_FLOATS), aligned(1), may_alias));
    typedef std::int16_t H __attribute__((vector_size(2 * HTPD_FLOATS)));
    return __builtin_convertvector(__builtin_convertvector(__builtin_convertvector(*reinterpret_cast<const B*>(p), H), I), V);
}
#endif

HTPD_FN void unpack(const std::int8_t* weights, const float* steps, std::size_t inputs, float* w) {
    const V s = load(steps), t = load(steps + kN);
    for (std::size_t i = 0; i < inputs; ++i, weights += 2 * kN, w += 2 * kN) {
        store(w, load_bytes(weights) * s);
        store(w + kN, load_bytes(weights + kN) * t);
    }
}

HTPD_FN void add_scaled(float* to, const std::int8_t* row, float step, std::size_t n) {
    std::size_t i = 0;
    for (; i + kN <= n; i += kN) store(to + i, load(to + i) + load_bytes(row + i) * step);
    for (; i < n; ++i) to[i] += static_cast<float>(row[i]) * step;
}

HTPD_FN float dot(const float* a, const float* b, std::size_t n) {
    V sum{};
    float rest = 0;
    std::size_t i = 0;
    for (; i + kN <= n; i += kN) sum += load(a + i) * load(b + i);
    for (; i < n; ++i) rest += a[i] * b[i];
    return sum_of(sum) + rest;
}

#ifdef HTPD_PAIRS
HTPD_IN I load_whole(const std::int16_t* p) {
    typedef std::int32_t W __attribute__((vector_size(4 * HTPD_FLOATS), aligned(2), may_alias));
    return *reinterpret_cast<const W*>(p);
}

HTPD_FN float to_whole(const float* x, std::size_t n, float most, std::int16_t* out) {
    V top{};
    for (std::size_t i = 0; i < n; i += kN) top = larger(larger(load(x + i), -load(x + i)), top);
    float highest = 0;
    for (std::size_t i = 0; i < kN; ++i) highest = top[i] > highest ? top[i] : highest;
    if (!(highest > 1e-30f && highest < 1e30f)) highest = 1;   // nothing but zeros, or a damaged table
    const V factor = all(most / highest);
    for (std::size_t i = 0; i < n; i += 2 * kN) HTPD_NARROW(out + i, load(x + i) * factor, load(x + i + kN) * factor);
    return highest / most;
}

HTPD_FN void widen(const std::int8_t* weights, std::size_t n, std::int16_t* w) {
    for (std::size_t i = 0; i < n; i += 2 * kN) HTPD_WIDEN16(w + i, weights + i);
}

template <int R>
HTPD_FN void whole_block(const std::int16_t* x, std::size_t x_step, const float* x_steps, std::size_t inputs, const std::int16_t* w, const float* w_steps,
                         const float* bias, float* y, std::size_t y_step) {
#define HTPD_EACH(DO) DO(0) DO(1) DO(2) DO(3) DO(4) DO(5) DO(6) DO(7) DO(8) DO(9) DO(10) DO(11)
#define HTPD_BEGIN(r) I a##r{}, b##r{}; const std::int16_t* const x##r = x + (r < R ? r : 0) * x_step;
#define HTPD_STEP(r) if constexpr (r < R) { const I s = HTPD_PAIR(x##r + i); a##r = HTPD_PAIRS(a##r, s, p); b##r = HTPD_PAIRS(b##r, s, q); }
#define HTPD_END(r)                                                                                           \
    if constexpr (r < R) {                                                                                    \
        store(y + r * y_step, __builtin_convertvector(a##r, V) * (load(w_steps) * x_steps[r]) + load(bias));  \
        store(y + r * y_step + kN, __builtin_convertvector(b##r, V) * (load(w_steps + kN) * x_steps[r]) + load(bias + kN)); \
    }
    HTPD_EACH(HTPD_BEGIN)
    for (std::size_t i = 0; i < inputs; i += 2, w += 4 * kN) {
        const I p = load_whole(w), q = load_whole(w + 2 * kN);
        HTPD_EACH(HTPD_STEP)
    }
    HTPD_EACH(HTPD_END)
#undef HTPD_EACH
#undef HTPD_BEGIN
#undef HTPD_STEP
#undef HTPD_END
}

HTPD_FN void whole_product(const std::int16_t* x, std::size_t x_step, const float* x_steps, std::size_t rows, std::size_t inputs, const std::int16_t* w,
                           const float* w_steps, const float* bias, float* y, std::size_t y_step) {
    using Block = void (*)(const std::int16_t*, std::size_t, const float*, std::size_t, const std::int16_t*, const float*, const float*, float*, std::size_t);
    static constexpr Block kRest[] = {nullptr,        whole_block<1>, whole_block<2>, whole_block<3>,  whole_block<4>,  whole_block<5>, whole_block<6>,
                                      whole_block<7>, whole_block<8>, whole_block<9>, whole_block<10>, whole_block<11>, whole_block<12>};
    for (; rows >= HTPD_ROWS; rows -= HTPD_ROWS, x += HTPD_ROWS * x_step, x_steps += HTPD_ROWS, y += HTPD_ROWS * y_step) {
        whole_block<HTPD_ROWS>(x, x_step, x_steps, inputs, w, w_steps, bias, y, y_step);
    }
    if (rows > 0) kRest[rows](x, x_step, x_steps, inputs, w, w_steps, bias, y, y_step);
}

constexpr Kernels kKernels{HTPD_LABEL, 2 * kN, product, unpack, shares, gelu, add_and_norm, add_scaled, dot, to_whole, widen, whole_product};
#else
constexpr Kernels kKernels{HTPD_LABEL, 2 * kN, product, unpack, shares, gelu, add_and_norm, add_scaled, dot, nullptr, nullptr, nullptr};
#endif

}  // namespace HTPD_NAME

#undef HTPD_FN
#undef HTPD_IN
#undef HTPD_NAME
#undef HTPD_LABEL
#undef HTPD_TARGET
#undef HTPD_FLOATS
#undef HTPD_ROWS
#undef HTPD_WIDEN
#undef HTPD_PAIRS
