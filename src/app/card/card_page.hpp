#pragma once

// The page the card and the rank emblems are painted on: shapes given by their distance, in units of the picture's own.
// Only for the painters.

#include "app/cues/cue_canvas.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace snooker::card::paint {

using cues::blend;
using cues::Picture;
using cues::Rgb;
using cues::hex;
using cues::kPi;
using cues::toPolygon;
using cues::toSegment;
using cues::V2;

using Shape = std::vector<V2>;

struct Stop {
    float at;
    Rgb colour;
};

inline Rgb along(std::initializer_list<Stop> stops, float t) {
    const Stop* last = stops.begin();
    for (const Stop& s : stops) {
        if (t <= s.at) return s.at > last->at ? blend(last->colour, s.colour, std::clamp((t - last->at) / (s.at - last->at), 0.0f, 1.0f)) : s.colour;
        last = &s;
    }
    return last->colour;
}

inline float roundBox(V2 p, V2 middle, V2 half, float round) { // Negative inside
    const float x = std::fabs(p.x - middle.x) - half.x + round, y = std::fabs(p.y - middle.y) - half.y + round;
    return cues::away(std::max(x, 0.0f), std::max(y, 0.0f)) + std::min(std::max(x, y), 0.0f) - round;
}

inline float ellipse(V2 p, V2 middle, V2 half) { // Near enough at the rim, which is all that shows
    const float x = (p.x - middle.x) / half.x, y = (p.y - middle.y) / half.y;
    const float r = cues::away(x, y);
    return (r - 1.0f) * std::min(half.x, half.y);
}

inline float hash(int n) { // The same picture every time
    const auto x = static_cast<uint32_t>(n) * 2654435761u;
    return static_cast<float>((x ^ (x >> 15)) % 10007u) / 10007.0f;
}

// A smooth line through a few points.
inline Shape curve(V2 a, V2 b, V2 c, V2 d, int steps = 24) {
    Shape out;
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps), u = 1.0f - t;
        const float w[4] = {u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t};
        out.push_back({w[0] * a.x + w[1] * b.x + w[2] * c.x + w[3] * d.x, w[0] * a.y + w[1] * b.y + w[2] * c.y + w[3] * d.y});
    }
    return out;
}

inline float toLine(V2 p, const Shape& line) {
    double nearest = 1e18;
    for (std::size_t i = 1; i < line.size(); ++i) nearest = std::min(nearest, cues::squaredToSegment(p, line[i - 1], line[i]));
    return static_cast<float>(std::sqrt(nearest));
}

// A picture measured in units; shapes are given by their distance, negative inside.
class Page {
public:
    Page(int w, int h, float unitsWide) : pic{w, h, std::vector<uint8_t>(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4)}, unit(unitsWide / static_cast<float>(w)) {}

    Picture pic;

    template <class Colour> void ground(Colour colour) {
        for (int y = 0; y < pic.h; ++y)
            for (int x = 0; x < pic.w; ++x) put(x, y, 1.0f, colour(at(x, y)));
    }
    template <class Distance, class Colour> void shaded(V2 from, V2 to, Distance distance, Colour colour, float alpha = 1.0f) {
        rows(from, to, [](float) {}, distance, colour, alpha);
    }
    // `row(y)` is told of each row before its pixels.
    template <class Row, class Distance, class Colour> void rows(V2 from, V2 to, Row row, Distance distance, Colour colour, float alpha) {
        const int x0 = std::max(0, static_cast<int>(from.x / unit) - 1), x1 = std::min(pic.w, static_cast<int>(to.x / unit) + 2);
        const int y0 = std::max(0, static_cast<int>(from.y / unit) - 1), y1 = std::min(pic.h, static_cast<int>(to.y / unit) + 2);
        for (int y = y0; y < y1; ++y) {
            row(at(0, y).y);
            for (int x = x0; x < x1; ++x) {
                const V2 p = at(x, y);
                const float a = alpha * std::clamp(0.5f - distance(p) / unit, 0.0f, 1.0f);
                if (a > 0.0f) put(x, y, a, colour(p));
            }
        }
    }
    template <class Distance> void shape(V2 from, V2 to, Distance distance, Rgb colour, float alpha = 1.0f) {
        shaded(from, to, distance, [colour](V2) { return colour; }, alpha);
    }
    void disc(V2 middle, float r, Rgb colour, float alpha = 1.0f) {
        shape({middle.x - r, middle.y - r}, {middle.x + r, middle.y + r}, [&](V2 p) { return cues::away(p.x - middle.x, p.y - middle.y) - r; }, colour, alpha);
    }
    void box(V2 from, V2 to, Rgb colour, float alpha = 1.0f) {
        const V2 middle{0.5f * (from.x + to.x), 0.5f * (from.y + to.y)}, half{0.5f * (to.x - from.x), 0.5f * (to.y - from.y)};
        shape(from, to, [&](V2 p) { return roundBox(p, middle, half, 0.0f); }, colour, alpha);
    }
    void polygon(const Shape& s, Rgb colour, float alpha = 1.0f) {
        V2 lo = s.front(), hi = lo;
        for (const V2& v : s) lo = {std::min(lo.x, v.x), std::min(lo.y, v.y)}, hi = {std::max(hi.x, v.x), std::max(hi.y, v.y)};
        edges_.clear();
        for (std::size_t i = 0, j = s.size() - 1; i < s.size(); j = i++) edges_.push_back({s[i], s[j]});
        rows(lo, hi, [&](float y) { nearRow(y, unit); }, [&](V2 p) {
            double nearest = 1e18;
            bool in = false;
            for (const Edge& e : near_) {
                nearest = std::min(nearest, cues::squaredToSegment(p, e.a, e.b));
                if (cues::crosses(p, e.a, e.b)) in = !in;
            }
            const auto d = static_cast<float>(std::sqrt(nearest));
            return in ? -d : d;
        }, [colour](V2) { return colour; }, alpha);
    }
    void line(const Shape& s, float width, Rgb colour, float alpha = 1.0f) {
        V2 lo = s.front(), hi = lo;
        for (const V2& v : s) lo = {std::min(lo.x, v.x), std::min(lo.y, v.y)}, hi = {std::max(hi.x, v.x), std::max(hi.y, v.y)};
        const float half = 0.5f * width;
        edges_.clear();
        for (std::size_t i = 1; i < s.size(); ++i) edges_.push_back({s[i - 1], s[i]});
        rows({lo.x - half, lo.y - half}, {hi.x + half, hi.y + half}, [&](float y) { nearRow(y, half + unit); }, [&](V2 p) {
            double nearest = 1e18;
            for (const Edge& e : near_) nearest = std::min(nearest, cues::squaredToSegment(p, e.a, e.b));
            return static_cast<float>(std::sqrt(nearest)) - half;
        }, [colour](V2) { return colour; }, alpha);
    }
    // Another picture, square, laid over this one.
    void picture(const Picture& from, V2 corner, float across, float alpha = 1.0f) {
        const float step = across / static_cast<float>(from.w);
        const auto part = [&](V2 p) { return &from.rgba[(static_cast<std::size_t>(std::clamp(static_cast<int>((p.y - corner.y) / step), 0, from.h - 1)) * static_cast<std::size_t>(from.w) + static_cast<std::size_t>(std::clamp(static_cast<int>((p.x - corner.x) / step), 0, from.w - 1))) * 4]; };
        const int x0 = std::max(0, static_cast<int>(corner.x / unit)), x1 = std::min(pic.w, static_cast<int>((corner.x + across) / unit));
        const int y0 = std::max(0, static_cast<int>(corner.y / unit)), y1 = std::min(pic.h, static_cast<int>((corner.y + across) / unit));
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const uint8_t* c = part(at(x, y));
                if (c[3] > 0) put(x, y, alpha * static_cast<float>(c[3]) / 255.0f, {c[0], c[1], c[2]});
            }
    }
    // Only what is inside stays.
    template <class Distance> void cut(Distance distance) {
        for (int y = 0; y < pic.h; ++y)
            for (int x = 0; x < pic.w; ++x) {
                uint8_t& a = pic.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(pic.w) + static_cast<std::size_t>(x)) * 4 + 3];
                a = cues::whole(static_cast<float>(a) * std::clamp(0.5f - distance(at(x, y)) / unit, 0.0f, 1.0f));
            }
    }

private:
    struct Edge {
        V2 a, b;
    };
    std::vector<Edge> edges_, near_; // Of the shape being painted, and those that can touch the row being painted
    void nearRow(float y, float reach) {
        near_.clear();
        for (const Edge& e : edges_)
            if (std::min(e.a.y, e.b.y) - reach <= y && std::max(e.a.y, e.b.y) + reach >= y) near_.push_back(e);
    }

    float unit;
    V2 at(int x, int y) const { return {(static_cast<float>(x) + 0.5f) * unit, (static_cast<float>(y) + 0.5f) * unit}; }
    void put(int x, int y, float a, Rgb c) { // Over what is there; a clear pixel takes the colour whole
        uint8_t* o = &pic.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(pic.w) + static_cast<std::size_t>(x)) * 4];
        const Rgb now = o[3] == 0 ? c : blend({o[0], o[1], o[2]}, c, a);
        o[0] = now.r, o[1] = now.g, o[2] = now.b;
        o[3] = cues::whole(255.0f * a + static_cast<float>(o[3]) * (1.0f - a));
    }
};

} // namespace snooker::card::paint
