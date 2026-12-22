#pragma once

#include <chrono>
#include <cstdint>
#include <random>

namespace snooker::app {

// The seed of a new match: it decides the racks and the AI's errors, so every match differs.
// `fixed` (--seed) reproduces one. The simulation itself only ever sees the seed.
inline uint64_t chooseMatchSeed(uint64_t fixed) {
    if (fixed != 0) return fixed;
    std::random_device rd;
    const uint64_t noise = (static_cast<uint64_t>(rd()) << 32) ^ rd();
    // The clock covers platforms whose random_device repeats itself
    const auto ticks = static_cast<uint64_t>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
    const uint64_t seed = noise ^ (ticks * 0x9E3779B97F4A7C15ULL);
    return seed != 0 ? seed : 1;
}

} // namespace snooker::app
