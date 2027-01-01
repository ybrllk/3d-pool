#pragma once

// Takes the numbers out of an unpacked model file. Columns hold each number as the step from the one before; 16-bit ones
// are split into low and high bytes.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace snooker::renderer {

struct ModelReader {
    std::span<const uint8_t> in;
    std::size_t at = 0;
    bool bad = false;

    template <class T> T one() {
        T v{};
        if (at + sizeof(T) > in.size()) {
            bad = true;
            return v;
        }
        std::memcpy(&v, in.data() + at, sizeof(T));
        at += sizeof(T);
        return v;
    }
    // A column of n numbers
    std::vector<uint16_t> wide(std::size_t n) {
        std::vector<uint16_t> out;
        if (bad || in.size() - at < n * 2) {
            bad = true;
            return out;
        }
        out.resize(n);
        uint16_t last = 0;
        for (std::size_t i = 0; i < n; ++i) out[i] = last = static_cast<uint16_t>(last + in[at + i] + 256 * in[at + n + i]);
        at += n * 2;
        return out;
    }
    std::vector<uint8_t> narrow(std::size_t n) {
        std::vector<uint8_t> out;
        if (bad || in.size() - at < n) {
            bad = true;
            return out;
        }
        out.resize(n);
        uint8_t last = 0;
        for (std::size_t i = 0; i < n; ++i) out[i] = last = static_cast<uint8_t>(last + in[at + i]);
        at += n;
        return out;
    }
};

inline float signedOf(uint16_t v) { return static_cast<float>(static_cast<int16_t>(v)) / 32767.0f; }

} // namespace snooker::renderer
