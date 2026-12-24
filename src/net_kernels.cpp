#include "net_kernels.hpp"

#include <array>

#if defined(__x86_64__)
#include <immintrin.h>
#endif

namespace htpd::net {

namespace {

#define HTPD_NAME plain
#define HTPD_LABEL "plain"
#define HTPD_TARGET
#define HTPD_FLOATS 4
#if defined(__aarch64__)
#define HTPD_ROWS 8   // 32 registers
#else
#define HTPD_ROWS 4
#endif
#include "net_kernels.inc"

#if defined(__x86_64__)
#define HTPD_NAME avx2
#define HTPD_LABEL "AVX2"
#define HTPD_TARGET __attribute__((target("avx2,fma")))
#define HTPD_FLOATS 8
#define HTPD_ROWS 6
#define HTPD_WIDEN(p) _mm256_cvtepi8_epi32(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(p)))
#include "net_kernels.inc"

#define HTPD_NAME avx512
#define HTPD_LABEL "AVX-512"
#define HTPD_TARGET __attribute__((target("avx512f,avx512dq,avx512bw,avx512vl,avx2,fma")))
#define HTPD_FLOATS 16
#define HTPD_ROWS 12
#define HTPD_WIDEN(p) _mm512_cvtepi8_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p)))
#include "net_kernels.inc"
#endif

struct Found {
    std::array<const Kernels*, 3> list{};
    std::size_t count = 0;
    Found() {
#if defined(__x86_64__)
        __builtin_cpu_init();
        if (__builtin_cpu_supports("avx512f") && __builtin_cpu_supports("avx512dq") && __builtin_cpu_supports("avx512bw") &&
            __builtin_cpu_supports("avx512vl")) {
            list[count++] = &avx512::kKernels;
        }
        if (__builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma")) list[count++] = &avx2::kKernels;
#endif
        list[count++] = &plain::kKernels;
    }
};

}  // namespace

std::span<const Kernels* const> kernels() {
    static const Found found;
    return {found.list.data(), found.count};
}

}  // namespace htpd::net
