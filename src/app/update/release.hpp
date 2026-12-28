#pragma once

// The update button's knowledge of versions. Only the game that testers get from the site has a number (CMake:
// POOL_RELEASE, given by the last job on GitHub); every other build never asks for a newer one.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace snooker::update {

#ifdef POOL_RELEASE
inline constexpr int kRelease = POOL_RELEASE;
#else
inline constexpr int kRelease = 0;
#endif

inline constexpr const char* kSite = "blackeight.barryhuong.com";

struct Release {
    int number = 0;
    uint64_t size = 0;
    std::string sha256; // 64 small hex digits
};

inline constexpr std::size_t kLongestAnswer = 1024;
// {"number":12,"size":9876543,"sha256":"..."}; nothing if it is anything else.
std::optional<Release> parseRelease(std::string_view answer);

} // namespace snooker::update
