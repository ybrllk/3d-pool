#include "app/rooms/room_shade.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::rooms {

namespace {
float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
uint8_t dot(float v) { return static_cast<uint8_t>(std::lround(255.0f * std::clamp(v, 0.0f, 1.0f))); }
} // namespace

cues::Picture shadeOf(std::span<const Footprint> things, float halfW, float halfL, int width) {
    cues::Picture out{width, std::max(1, static_cast<int>(std::lround(static_cast<float>(width) * halfL / halfW))), {}};
    out.rgba.reserve(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 4);
    for (int row = 0; row < out.h; ++row)
        for (int col = 0; col < out.w; ++col) {
            const float x = ((static_cast<float>(col) + 0.5f) / static_cast<float>(out.w) * 2.0f - 1.0f) * halfW;
            const float z = ((static_cast<float>(row) + 0.5f) / static_cast<float>(out.h) * 2.0f - 1.0f) * halfL;
            float light = 1.0f;
            for (const Footprint& f : things) {
                const float dx = x - f.x, dz = z - f.z;
                const float off = f.round ? std::hypot(dx, dz) - f.halfX
                                          : std::hypot(std::max(std::fabs(dx) - f.halfX, 0.0f), std::max(std::fabs(dz) - f.halfZ, 0.0f)) + std::min(std::max(std::fabs(dx) - f.halfX, std::fabs(dz) - f.halfZ), 0.0f);
                light *= 1.0f - f.depth * smooth(0.5f - 0.5f * off / f.soft);
            }
            out.rgba.insert(out.rgba.end(), {0, 0, 0, dot(1.0f - light)});
        }
    return out;
}

cues::Picture softSpot(int width) {
    cues::Picture out{width, width, {}};
    out.rgba.reserve(static_cast<std::size_t>(width) * static_cast<std::size_t>(width) * 4);
    const float half = 0.5f * static_cast<float>(width);
    for (int row = 0; row < width; ++row)
        for (int col = 0; col < width; ++col) {
            const float r = std::hypot(static_cast<float>(col) + 0.5f - half, static_cast<float>(row) + 0.5f - half) / half;
            const float a = smooth(1.0f - r);
            out.rgba.insert(out.rgba.end(), {255, 255, 255, dot(a * a)});
        }
    return out;
}

} // namespace snooker::rooms
