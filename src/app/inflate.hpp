#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace snooker {

// Unpacks raw deflate data (RFC 1951). Nothing if it is broken or does not come out at exactly `size` bytes.
std::optional<std::vector<uint8_t>> inflate(std::span<const uint8_t> packed, std::size_t size);

} // namespace snooker
