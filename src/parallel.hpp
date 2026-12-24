// Work for several processors.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <system_error>
#include <thread>
#include <vector>

namespace htpd {

// The processors of this computer, at most 8; or as many as asked for.
inline unsigned processors(unsigned asked = 0) {
    return asked > 0 ? std::min(asked, 64u) : std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
}

// Calls work(i, own) for every i below `count`, on up to `threads` processors at once. Each of them makes its `own` once.
template <class Make, class Work>
void parallel_with(std::size_t count, unsigned threads, const Make& make, const Work& work) {
    std::atomic<std::size_t> next{0};
    const auto run = [&] {
        auto own = make();
        for (std::size_t i = next.fetch_add(1); i < count; i = next.fetch_add(1)) work(i, own);
    };
    std::vector<std::jthread> others;
    for (std::size_t t = 1; t < std::min<std::size_t>(threads, count); ++t) {
        try {
            others.emplace_back(run);
        } catch (const std::system_error&) {
            break;   // no more threads to have: the others do the work
        }
    }
    run();
}

template <class Work>
void parallel(std::size_t count, unsigned threads, const Work& work) {
    parallel_with(count, threads, [] { return 0; }, [&](std::size_t i, int) { work(i); });
}

}  // namespace htpd
