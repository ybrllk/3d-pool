#pragma once

// What the cue painters share: a picture in millimetres that closes round the cue, and shapes by their distance.

#include "app/cues/cue_art.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace snooker::cues {

inline constexpr float kPi = 3.14159265f;
inline constexpr float kRound = 80.0f; // Once round the handle, in the painter's millimetres
inline constexpr float kFront = 50.0f; // Of those, the line that faces the player in the menus; patterns have a row on it

struct V2 {
    float x = 0.0f, y = 0.0f; // Along the handle, and round it
};

constexpr Rgb hex(uint32_t c) {
    return {static_cast<uint8_t>(c >> 16), static_cast<uint8_t>(c >> 8), static_cast<uint8_t>(c)};
}
inline constexpr Rgb kAsh = hex(0xe5cd9c), kAshGrain = hex(0xa9813f);
inline constexpr Rgb kSteel = hex(0xc9ccd4), kSilver = hex(0xb9bcc6), kGold = hex(0xd6b062), kPaleGold = hex(0xf1d483);

inline float wrapped(float y) { return y - kRound * std::round(y / kRound); } // The nearer way round

// A picture to paint on in millimetres. Whatever crosses the seam comes in again on the other side.
class Canvas {
public:
    Canvas(float length, int w, int h, float from = 0.0f) // `from`: where the picture's left edge is
        : pic{w, h, std::vector<uint8_t>(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4)},
          sx(length / static_cast<float>(w)), sy(kRound / static_cast<float>(h)), px(0.5f * (sx + sy)), left(from) {}

    Picture pic;

    // `cover(p)` in 0..1 for each pixel between x0 and x1, painted with `colour(p)`.
    template <class Cover, class Colour> void paint(float x0, float x1, Cover cover, Colour colour, uint8_t finish) {
        const int c0 = std::max(0, static_cast<int>(std::floor((x0 - left) / sx)) - 1), c1 = std::min(pic.w, static_cast<int>(std::ceil((x1 - left) / sx)) + 1);
        for (int row = 0; row < pic.h; ++row)
            for (int c = c0; c < c1; ++c) put(c, row, cover, colour, finish);
    }
    // A shape by its distance (negative inside), about `at`: `distance(q)` with q from there. One colour, or one by the place.
    template <class Distance> void shape(V2 at, V2 half, Distance distance, Rgb colour, uint8_t finish) {
        shaded(at, half, distance, [colour](V2) { return colour; }, finish);
    }
    template <class Distance, class Colour> void shaded(V2 at, V2 half, Distance distance, Colour colour, uint8_t finish) {
        const int c0 = std::max(0, static_cast<int>(std::floor((at.x - half.x - left) / sx)) - 1);
        const int c1 = std::min(pic.w, static_cast<int>(std::ceil((at.x + half.x - left) / sx)) + 1);
        const int rows = std::min(pic.h, static_cast<int>(2.0f * half.y / sy) + 4);
        const int r0 = static_cast<int>(std::floor((at.y - half.y) / sy)) - 1;
        const auto cover = [&](V2 p) { return std::clamp(0.5f - distance(V2{p.x - at.x, wrapped(p.y - at.y)}) / px, 0.0f, 1.0f); };
        for (int i = 0; i < rows; ++i) {
            const int row = ((r0 + i) % pic.h + pic.h) % pic.h;
            for (int c = c0; c < c1; ++c) put(c, row, cover, [&](V2 p) { return colour(V2{p.x - at.x, wrapped(p.y - at.y)}); }, finish);
        }
    }
    void band(float x0, float x1, Rgb colour, uint8_t finish) {
        const auto cover = [&](V2 p) { return std::clamp(0.5f + std::min(p.x - x0, x1 - p.x) / px, 0.0f, 1.0f); };
        paint(x0, x1, cover, [&](V2) { return colour; }, finish);
    }

    float pixel() const { return px; }

private:
    float sx, sy, px, left;

    template <class Cover, class Colour> void put(int c, int row, Cover& cover, Colour&& colour, uint8_t finish) {
        const V2 p{left + (static_cast<float>(c) + 0.5f) * sx, (static_cast<float>(row) + 0.5f) * sy};
        const float a = cover(p);
        if (a <= 0.0f) return;
        const Rgb col = colour(p);
        uint8_t* o = &pic.rgba[(static_cast<std::size_t>(row) * static_cast<std::size_t>(pic.w) + static_cast<std::size_t>(c)) * 4];
        const auto mix = [a](uint8_t from, uint8_t to) {
            return static_cast<uint8_t>(std::lround(static_cast<float>(from) + (static_cast<float>(to) - static_cast<float>(from)) * a));
        };
        o[0] = mix(o[0], col.r), o[1] = mix(o[1], col.g), o[2] = mix(o[2], col.b);
        o[3] = mix(o[3], finish);
    }
};

// ------------------------------------------------------------------------------------------- shapes
inline float toSegment(V2 p, V2 a, V2 b) {
    const float px = p.x - a.x, py = p.y - a.y, bx = b.x - a.x, by = b.y - a.y;
    const float h = std::clamp((px * bx + py * by) / std::max(1e-9f, bx * bx + by * by), 0.0f, 1.0f);
    return std::hypot(px - bx * h, py - by * h);
}

inline float toPolygon(V2 p, std::span<const V2> v) { // Negative inside
    float d = 1e9f;
    bool in = false;
    for (std::size_t i = 0, j = v.size() - 1; i < v.size(); j = i++) {
        d = std::min(d, toSegment(p, v[i], v[j]));
        if ((v[i].y > p.y) != (v[j].y > p.y) && p.x < (v[j].x - v[i].x) * (p.y - v[i].y) / (v[j].y - v[i].y) + v[i].x) in = !in;
    }
    return in ? -d : d;
}

inline Rgb blend(Rgb a, Rgb b, float t) {
    const auto m = [t](uint8_t x, uint8_t y) { return static_cast<uint8_t>(std::lround(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t)); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
}

// A brush-stroke cloud, about 80 long at k = 1.
void cloud(Canvas& c, V2 at, float k, Rgb colour, uint8_t finish = kLacquer);

} // namespace snooker::cues
