// A quick checksum: eight bytes at once. Good enough for a hash table and to find a damaged file, not against an enemy.
#pragma once

#include <cstdint>
#include <cstring>
#include <string_view>

namespace htpd {

inline std::uint64_t fast_hash(std::string_view s, std::uint64_t start = 0x2545F4914F6CDD1Du) {
    constexpr std::uint64_t kMix = 0xFF51AFD7ED558CCDu;
    std::uint64_t h = start;
    for (; s.size() >= 8; s.remove_prefix(8)) {
        std::uint64_t v;
        std::memcpy(&v, s.data(), 8);
        h = (h ^ v) * kMix;
        h ^= h >> 32;
    }
    std::uint64_t rest = s.size() + 1;
    for (const char c : s) rest = rest << 8 | static_cast<unsigned char>(c);
    h = (h ^ rest) * kMix;
    return h ^ (h >> 32);
}

}  // namespace htpd
