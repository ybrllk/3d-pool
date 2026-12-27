#include "app/renderer/shared_corners.hpp"

#include <cstring>
#include <string_view>
#include <unordered_map>

namespace snooker::renderer {

SharedCorners shareCorners(std::span<const float> corners, std::size_t width) {
    SharedCorners out;
    if (width == 0) return out;
    const std::size_t n = corners.size() / width;
    std::unordered_map<std::string_view, std::uint16_t> seen; // By the bytes: alike to the last bit
    seen.reserve(n);
    out.places.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        const std::string_view key(reinterpret_cast<const char*>(corners.data() + i * width), width * sizeof(float));
        const auto found = seen.find(key);
        if (found != seen.end()) {
            out.places.push_back(found->second);
            continue;
        }
        if (out.first.size() > 0xFFFF) return {};
        const auto place = static_cast<std::uint16_t>(out.first.size());
        seen.emplace(key, place);
        out.first.push_back(static_cast<std::uint32_t>(i));
        out.places.push_back(place);
    }
    return out;
}

} // namespace snooker::renderer
