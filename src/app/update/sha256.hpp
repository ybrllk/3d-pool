#pragma once

// SHA-256 (FIPS 180-4): whether a downloaded file is the one that was published.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace snooker::update {

class Sha256 {
public:
    void add(const void* data, std::size_t size);
    std::string hex(); // Ends it: add nothing more

private:
    void block(const unsigned char* p);

    std::array<uint32_t, 8> h_{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::array<unsigned char, 64> rest_{};
    std::size_t held_ = 0;
    uint64_t size_ = 0;
};

} // namespace snooker::update
