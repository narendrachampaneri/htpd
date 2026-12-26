#include "net_kernels.hpp"

#include <array>

#if defined(__x86_64__)
#include <cpuid.h>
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
#define HTPD_PAIR(p) reinterpret_cast<I>(_mm256_castps_si256(_mm256_broadcast_ss(reinterpret_cast<const float*>(p))))
#define HTPD_WIDEN16(to, from)                                               \
    _mm256_storeu_si256(reinterpret_cast<__m256i_u*>(to),                    \
                        _mm256_cvtepi8_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i_u*>(from))))
#define HTPD_NARROW(to, a, b)                                                \
    _mm256_storeu_si256(reinterpret_cast<__m256i_u*>(to),                    \
                        _mm256_permute4x64_epi64(_mm256_packs_epi32(_mm256_cvtps_epi32(a), _mm256_cvtps_epi32(b)), 0xD8))

#define HTPD_NAME avx2
#define HTPD_LABEL "AVX2"
#define HTPD_TARGET __attribute__((target("avx2,fma")))
#define HTPD_FLOATS 8
#define HTPD_ROWS 6
#define HTPD_WIDEN(p) _mm256_cvtepi8_epi32(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(p)))
#define HTPD_PAIRS(sum, a, b) \
    ((sum) + reinterpret_cast<I>(_mm256_madd_epi16(reinterpret_cast<__m256i>(a), reinterpret_cast<__m256i>(b))))
#include "net_kernels.inc"

#define HTPD_NAME avx2_vnni
#define HTPD_LABEL "AVX2 VNNI"
#define HTPD_TARGET __attribute__((target("avx2,fma,avxvnni")))
#define HTPD_FLOATS 8
#define HTPD_ROWS 6
#define HTPD_WIDEN(p) _mm256_cvtepi8_epi32(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(p)))
#define HTPD_PAIRS(sum, a, b) \
    reinterpret_cast<I>(_mm256_dpwssd_avx_epi32(reinterpret_cast<__m256i>(sum), reinterpret_cast<__m256i>(a), reinterpret_cast<__m256i>(b)))
#include "net_kernels.inc"
#undef HTPD_PAIR
#undef HTPD_WIDEN16
#undef HTPD_NARROW

#define HTPD_NAME avx512
#define HTPD_LABEL "AVX-512"
#define HTPD_TARGET __attribute__((target("avx512f,avx512dq,avx512bw,avx512vl,avx2,fma")))
#define HTPD_FLOATS 16
#define HTPD_ROWS 12
#define HTPD_WIDEN(p) _mm512_cvtepi8_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p)))
#include "net_kernels.inc"

#define HTPD_NAME avx512_vnni
#define HTPD_LABEL "AVX-512 VNNI"
#define HTPD_TARGET __attribute__((target("avx512f,avx512dq,avx512bw,avx512vl,avx512vnni,avx2,fma")))
#define HTPD_FLOATS 16
#define HTPD_ROWS 12
#define HTPD_WIDEN(p) _mm512_cvtepi8_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p)))
#define HTPD_PAIR(p) reinterpret_cast<I>(_mm512_castps_si512(_mm512_broadcastss_ps(_mm_load_ss(reinterpret_cast<const float*>(p)))))
#define HTPD_WIDEN16(to, from) _mm512_storeu_si512(to, _mm512_cvtepi8_epi16(_mm256_loadu_si256(reinterpret_cast<const __m256i_u*>(from))))
#define HTPD_NARROW(to, a, b)                                                                                    \
    (_mm256_storeu_si256(reinterpret_cast<__m256i_u*>(to), _mm512_cvtsepi32_epi16(_mm512_cvtps_epi32(a))),       \
     _mm256_storeu_si256(reinterpret_cast<__m256i_u*>((to) + kN), _mm512_cvtsepi32_epi16(_mm512_cvtps_epi32(b))))
#define HTPD_PAIRS(sum, a, b) \
    reinterpret_cast<I>(_mm512_dpwssd_epi32(reinterpret_cast<__m512i>(sum), reinterpret_cast<__m512i>(a), reinterpret_cast<__m512i>(b)))
#include "net_kernels.inc"
#endif

#if defined(__x86_64__)
// __builtin_cpu_supports("avxvnni"), which Clang 18 does not know: the processor says it itself.
bool has_avx_vnni() {
    unsigned a = 0, b = 0, c = 0, d = 0;
    return __get_cpuid_count(7, 1, &a, &b, &c, &d) != 0 && (a >> 4 & 1u) != 0;
}
#endif

struct Found {
    std::array<const Kernels*, 5> list{};
    std::size_t count = 0;
    Found() {
#if defined(__x86_64__)
        __builtin_cpu_init();
        if (__builtin_cpu_supports("avx512f") && __builtin_cpu_supports("avx512dq") && __builtin_cpu_supports("avx512bw") &&
            __builtin_cpu_supports("avx512vl")) {
            if (__builtin_cpu_supports("avx512vnni")) list[count++] = &avx512_vnni::kKernels;
            list[count++] = &avx512::kKernels;
        }
        if (__builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma")) {
            if (has_avx_vnni()) list[count++] = &avx2_vnni::kKernels;
            list[count++] = &avx2::kKernels;
        }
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
