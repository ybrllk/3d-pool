#include "app/cues/cue_gallery.hpp"

#include <vector>

namespace snooker::cues {

namespace {

constexpr Rgb kWhite{255, 255, 255}, kBlack{0, 0, 0};

float chance(int a, int b, int seed) {
    uint32_t n = static_cast<uint32_t>(a) * 374761393u + static_cast<uint32_t>(b) * 668265263u + static_cast<uint32_t>(seed) * 2246822519u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return static_cast<float>((n ^ (n >> 16)) & 0xffffu) / 65535.0f;
}

float smooth(float lo, float hi, float v) {
    const float t = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Clouds that close round the cue, 0 to 1. `cell`: millimetres along it; `rows`: how many go round.
float mist(V2 p, float cell, int rows, int octaves, int seed) {
    float sum = 0.0f, weight = 0.5f, total = 0.0f;
    for (int o = 0; o < octaves; ++o) {
        const float x = p.x / cell, y = p.y / kRound * static_cast<float>(rows), fx = std::floor(x), fy = std::floor(y), u = x - fx, v = y - fy;
        const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
        const int row = ((iy % rows) + rows) % rows, next = row + 1 < rows ? row + 1 : 0;
        const float a = chance(ix, row, seed + o), b = chance(ix + 1, row, seed + o), d = chance(ix, next, seed + o), e = chance(ix + 1, next, seed + o);
        const float su = u * u * (3.0f - 2.0f * u), sv = v * v * (3.0f - 2.0f * v);
        const float top = a + (b - a) * su, low = d + (e - d) * su;
        sum += weight * (top + (low - top) * sv);
        total += weight;
        weight *= 0.5f, cell *= 0.5f, rows *= 2;
    }
    return sum / total;
}

struct Stop {
    float at;
    Rgb colour;
};
Rgb along(std::initializer_list<Stop> stops, float t) {
    const Stop* last = stops.begin();
    for (const Stop& s : stops) {
        if (t <= s.at) return s.at > last->at ? blend(last->colour, s.colour, std::clamp((t - last->at) / (s.at - last->at), 0.0f, 1.0f)) : s.colour;
        last = &s;
    }
    return last->colour;
}

// The nearest and the second nearest of scattered points: how far `p` is from the line between them, and whose side it is on.
struct Cell {
    float edge;
    int id;
};
Cell cells(V2 p, float size, int rows, int seed) {
    const float high = kRound / static_cast<float>(rows);
    const int cx = static_cast<int>(std::floor(p.x / size)), cy = static_cast<int>(std::floor(p.y / high));
    struct Near {
        V2 at;
        float d;
        int id;
    } a{{}, 1e9f, 0};
    std::array<Near, 25> all{};
    int n = 0;
    for (int i = -2; i <= 2; ++i)
        for (int j = -2; j <= 2; ++j) {
            const int row = (((cy + j) % rows) + rows) % rows;
            const V2 at{(static_cast<float>(cx + i) + 0.15f + 0.7f * chance(cx + i, row, seed)) * size, (static_cast<float>(cy + j) + 0.15f + 0.7f * chance(cx + i, row, seed + 1)) * high};
            const Near one{at, away(p.x - at.x, p.y - at.y), (cx + i + 1000) * 16 + row};
            all[static_cast<std::size_t>(n++)] = one;
            if (one.d < a.d) a = one;
        }
    float edge = 1e9f;
    for (const Near& b : all) {
        if (0.5f * (b.d - a.d) > edge + 0.01f) continue; // Too far away to be the second nearest
        const float gap = away(b.at.x - a.at.x, b.at.y - a.at.y);
        if (gap > 0.01f) edge = std::min(edge, (b.d * b.d - a.d * a.d) / (2.0f * gap));
    }
    return {edge, a.id};
}

template <class Colour> void cover(Canvas& c, float x0, float x1, Colour colour, uint8_t finish) {
    c.paint(x0, x1, [&](V2 p) { return std::clamp(0.5f + std::min(p.x - x0, x1 - p.x) / c.pixel(), 0.0f, 1.0f); }, colour, finish);
}

void rings(Canvas& c, const Stretch& s, Rgb ring, Rgb line, Rgb cap, bool joint = true) {
    const float w = 9.0f * s.trim, end = s.end - 40.0f * s.trim;
    if (joint) {
        c.band(s.joint - 1.0f, s.joint + 13.0f * s.trim, kSteel, kMetal);
        c.band(s.joint + 13.0f * s.trim, s.joint + 13.0f * s.trim + w, ring, kMetal);
        c.band(s.joint + 13.0f * s.trim + 0.36f * w, s.joint + 13.0f * s.trim + 0.60f * w, line, kLacquer);
    }
    c.band(end + w, s.end + 8.0f, cap, kLacquer);
    c.band(end, end + w, ring, kMetal);
    c.band(end + 0.36f * w, end + 0.60f * w, line, kLacquer);
}

// ------------------------------------------------------------------------------------------- resin and wood
void river(Canvas& c, const Stretch& s) {
    const auto bank = [](float x, float side) { // Two rivers, one on each side of the cue
        return kFront + side * 0.5f * kRound + 7.5f * std::sin(x / 52.0f + side * 2.0f) + 3.5f * std::sin(x / 19.0f + side);
    };
    const auto depth = [&](V2 p) { // Millimetres from the bank, positive in the water
        float in = -1e9f;
        for (const float side : {0.0f, 1.0f}) {
            const float half = 8.5f + 4.0f * std::sin(p.x / 34.0f + side * 1.7f) + 5.0f * (mist(p, 9.0f, 12, 3, 40) - 0.5f);
            in = std::max(in, half - std::fabs(wrapped(p.y - bank(p.x, side))));
        }
        return in;
    };
    cover(c, s.joint, s.end, [&](V2 p) {
        const float in = depth(p);
        if (in > 0.0f) {
            const float swirl = mist({p.x + 12.0f * mist(p, 22.0f, 6, 3, 9), p.y}, 26.0f, 5, 4, 12);
            const Rgb water = along({{0.0f, hex(0x054a63)}, {0.45f, hex(0x0a92a8)}, {0.7f, hex(0x35d0cc)}, {1.0f, hex(0xd6fff4)}}, 1.35f * swirl - 0.10f + 0.20f * smooth(8.0f, 0.0f, in));
            return blend(water, hex(0xe8fff8), 0.85f * smooth(0.9f, 0.1f, in)); // Foam at the bank
        }
        const float warp = mist(p, 30.0f, 6, 4, 3), n = mist({p.x + 26.0f * warp, p.y + 14.0f * warp}, 17.0f, 8, 4, 5);
        const float rings_ = 0.5f + 0.5f * std::sin(n * 58.0f);
        Rgb wood = along({{0.0f, hex(0x2c1408)}, {0.35f, hex(0x6d3512)}, {0.7f, hex(0xb0672a)}, {1.0f, hex(0xe3a254)}}, 0.62f * n + 0.38f * rings_);
        const Cell eye = cells(p, 17.0f, 6, 21); // The eyes of burl
        wood = blend(wood, hex(0x231006), 0.7f * smooth(2.6f, 0.4f, std::fabs(eye.edge - 6.5f)) * (eye.id % 3 == 0 ? 1.0f : 0.0f));
        return blend(wood, hex(0x120803), 0.85f * smooth(-3.4f, 0.0f, in)); // The bark
    }, kLacquer);
    rings(c, s, kSteel, hex(0x0a92a8), hex(0x1c0f08));
}

// ------------------------------------------------------------------------------------------- folded steel
void foldedSteel(Canvas& c, const Stretch& s) {
    const float length = s.end - s.joint;
    cover(c, s.joint, s.end, [&](V2 p) {
        const float t = (p.x - s.joint) / length;
        const float bend = mist(p, 46.0f, 4, 3, 7), fine = mist(p, 15.0f, 10, 3, 8);
        const float layers = p.x * 0.030f + 5.4f * bend + 1.2f * fine + 0.45f * std::sin(2.0f * kPi * p.y / kRound);
        const float line = std::fabs(2.0f * (layers * 2.4f - std::floor(layers * 2.4f)) - 1.0f), etch = smooth(0.30f, 0.62f, line);
        // Tempered by heat: straw, purple, blue, and bare steel again
        const Rgb heat = along({{0.0f, hex(0xdfe4ea)}, {0.30f, hex(0xe0e4e8)}, {0.44f, hex(0xe6c071)}, {0.55f, hex(0xb0627c)}, {0.66f, hex(0x6a50b4)}, {0.80f, hex(0x2f7fd4)}, {0.94f, hex(0x9fd0ea)}, {1.0f, hex(0xdfe4ea)}}, t + 0.10f * (bend - 0.5f));
        return blend(blend(heat, kBlack, 0.72f), heat, etch);
    }, kMetal);
    rings(c, s, hex(0x24262b), hex(0xd9a441), hex(0x141518));
}

// ------------------------------------------------------------------------------------------- mended lacquer
void goldenSeams(Canvas& c, const Stretch& s) {
    const auto seam = [&](V2 p) {
        const V2 q{p.x + 7.0f * (mist(p, 14.0f, 8, 3, 61) - 0.5f), p.y + 7.0f * (mist(p, 14.0f, 8, 3, 62) - 0.5f)};
        return cells(q, 47.0f, 2, 33);
    };
    cover(c, s.joint > 0.0f ? 0.0f : s.joint, s.end, [&](V2 p) {
        const Cell k = seam(p);
        const int kind = k.id * 7 % 5;
        const Rgb glaze = kind == 0 ? hex(0x0d5c58) : kind == 1 ? hex(0xe9e3d2) : kind == 2 ? hex(0x17233f) : hex(0x101116);
        const float light = mist(p, 40.0f, 4, 4, 70);
        Rgb out = blend(blend(glaze, kBlack, 0.30f), blend(glaze, kWhite, kind == 1 ? 0.35f : 0.13f), light);
        if (kind == 1) { // A piece of blue and white, with a wave on it
            const float r = away(std::fmod(p.x + 800.0f, 14.0f) - 7.0f, wrapped(p.y - kRound / 6.0f * std::round(p.y * 6.0f / kRound)));
            const float ring = std::fabs(std::fmod(r, 3.1f) - 1.5f);
            out = blend(out, hex(0x2b4fa0), 0.75f * smooth(0.65f, 0.25f, ring) * smooth(7.4f, 6.6f, r));
        }
        return blend(out, kBlack, 0.5f * smooth(3.4f, 1.0f, k.edge));
    }, kLacquer);
    c.paint(s.joint > 0.0f ? 0.0f : s.joint, s.end, [&](V2 p) {
        const float wide = 0.55f + 1.35f * mist(p, 21.0f, 5, 3, 90);
        return std::clamp(0.5f + (wide - seam(p).edge) / c.pixel(), 0.0f, 1.0f);
    }, [&](V2 p) { return blend(hex(0xc98f2a), hex(0xffe9a6), mist(p, 6.0f, 16, 2, 91)); }, kGilt);
    rings(c, s, kPaleGold, hex(0x101116), hex(0x101116));
}

// ------------------------------------------------------------------------------------------- the night sky
void deepSpace(Canvas& c, const Stretch& s) {
    const float from = s.joint > 0.0f ? 0.0f : s.joint;
    cover(c, from, s.end, [&](V2 p) {
        const float warp = mist(p, 60.0f, 3, 4, 101), n = mist({p.x + 40.0f * warp, p.y + 18.0f * warp}, 42.0f, 4, 6, 102), hue = mist(p, 90.0f, 2, 3, 103);
        const float band = 1.0f - smooth(4.0f, 30.0f, std::fabs(wrapped(p.y - kFront - 13.0f * std::sin(p.x / 78.0f)))); // The milky way winds along it
        const Rgb gas = along({{0.0f, hex(0x1746c8)}, {0.40f, hex(0x7b2fe0)}, {0.62f, hex(0xf0469c)}, {1.0f, hex(0xffa25a)}}, smooth(0.25f, 0.75f, hue) + 0.25f * (n - 0.5f));
        Rgb out = blend(hex(0x050514), hex(0x14123e), n);
        out = blend(out, gas, 0.92f * band * smooth(0.34f, 0.72f, n));
        out = blend(out, kWhite, 0.65f * band * smooth(0.64f, 0.86f, n));
        return blend(out, hex(0x03030c), 0.72f * smooth(0.55f, 0.72f, mist(p, 24.0f, 6, 4, 104)) * band); // Dust in front of it
    }, kLacquer);
    const int stars = static_cast<int>((s.end - from) * 0.9f);
    for (int i = 0; i < stars; ++i) {
        const V2 at{from + chance(i, 1, 110) * (s.end - from), chance(i, 2, 110) * kRound};
        const float k = chance(i, 3, 110), r = std::max(0.42f * c.pixel(), 0.25f + 1.05f * k * k * k * k * k);
        c.shape(at, {r, r}, [r](V2 q) { return away(q.x, q.y) - r; }, i % 6 == 0 ? hex(0xffdca8) : i % 5 == 0 ? hex(0xa6d4ff) : kWhite, kGilt);
        if (k > 0.965f) { // A few large ones with rays
            const float l = 4.0f + 90.0f * (k - 0.965f);
            c.shape(at, {l, l}, [l](V2 q) { return std::min(std::fabs(q.y) * l / 0.9f + std::fabs(q.x) - l, std::fabs(q.x) * l / 0.9f + std::fabs(q.y) - l) * 0.9f / l; }, kWhite, kGilt);
        }
    }
    rings(c, s, hex(0x9a8cff), hex(0x0a0a22), hex(0x0a0a22));
}

// ------------------------------------------------------------------------------------------- koi
void fish(Canvas& c, V2 at, float length, float way, Rgb body, Rgb patch, int seed) { // `way`: 1 towards the tip
    const auto spine = [=](float t) { return 5.6f * std::sin(5.0f * t + static_cast<float>(seed)) * (0.25f + t); }; // t: 0 the nose, 1 the root of the tail
    const auto wide = [=](float t) { return t < 0.0f || t > 1.0f ? 0.0f : 0.112f * length * std::pow(std::max(0.0f, std::sin(kPi * std::pow(t, 0.62f) * 0.97f + 0.05f)), 0.7f) * (1.0f - 0.30f * t); };
    const auto place = [=](V2 q) { return V2{way * q.x / length + 0.42f, q.y}; };
    const V2 half{0.95f * length, 21.0f};
    const auto fan = [=](V2 q, float root, float lean, float long_, float broad) { // A fin that opens backwards
        const float x = (q.x - root) * length, y = q.y - spine(root), cs = std::cos(lean), sn = std::sin(lean);
        const float u = x * cs + y * sn, v = -x * sn + y * cs;
        return std::max(std::fabs(v) - broad * std::clamp(u / long_, 0.0f, 1.0f) - 0.3f, std::max(-u, u - long_ * (0.94f + 0.06f * std::cos(v * 1.1f))));
    };
    const auto fins = [=](V2 q) {
        const V2 p = place(q);
        return std::min({fan(p, 0.96f, 0.42f, 0.30f * length, 0.075f * length), fan(p, 0.96f, -0.42f, 0.30f * length, 0.075f * length), fan(p, 0.27f, 0.95f, 0.20f * length, 0.060f * length),
                         fan(p, 0.27f, -0.95f, 0.20f * length, 0.060f * length), fan(p, 0.62f, 0.75f, 0.12f * length, 0.035f * length), fan(p, 0.62f, -0.75f, 0.12f * length, 0.035f * length)});
    };
    c.shaded(at, half, fins, [=](V2 q) { return blend(blend(body, kWhite, 0.45f), blend(body, hex(0x24406a), 0.35f), 0.5f + 0.5f * std::sin(q.y * 3.4f + q.x * 0.6f)); }, kLacquer);
    const auto skin = [=](V2 q) {
        const V2 p = place(q);
        return std::max(std::fabs(p.y - spine(p.x)) - wide(p.x), std::max(-p.x, p.x - 1.0f) * length);
    };
    c.shape(at, half, [=](V2 q) { return skin(q) - 0.9f; }, hex(0x0a1c33), kLacquer);
    c.shaded(at, half, skin, [=](V2 q) {
        const V2 p = place(q);
        const float across = (p.y - spine(p.x)) / std::max(0.1f, wide(p.x));
        const float mark = mist({(p.x + static_cast<float>(seed) * 3.0f) * 70.0f, q.y + 40.0f}, 17.0f, 5, 3, 130 + seed);
        const float scales = std::fabs(std::sin(q.x * 1.15f + q.y * 1.15f) * std::sin(q.x * 1.15f - q.y * 1.15f));
        Rgb out = blend(body, patch, smooth(0.48f, 0.53f, mark));
        out = blend(out, kBlack, 0.34f * across * across);
        if (p.x > 0.16f) out = blend(out, kWhite, scales < 0.12f ? 0.38f : 0.0f);
        return away((p.x - 0.075f) * length, std::fabs(p.y - spine(p.x)) - 0.55f * wide(0.075f)) < 0.021f * length ? hex(0x101014) : out;
    }, kLacquer);
}

void twoKoi(Canvas& c, const Stretch& s) {
    const float length = s.end - s.joint;
    cover(c, s.joint, s.end, [&](V2 p) {
        const float n = mist(p, 44.0f, 4, 4, 121), web = std::fabs(mist(p, 21.0f, 7, 3, 122) - 0.5f);
        const Rgb deep = blend(hex(0x071a3c), hex(0x135088), n);
        return blend(deep, hex(0x8fe0f2), 0.55f * smooth(0.035f, 0.0f, web) * smooth(0.35f, 0.65f, n));
    }, kLacquer);
    // Waves, ring in ring, over the last third
    const float wave = 26.0f * std::max(0.7f, s.trim), start = s.joint + 0.66f * length;
    for (int i = static_cast<int>((s.end - start) / (0.5f * wave)) + 1; i >= 0; --i)
        for (int k = 0; k < 4; ++k) {
            const V2 at{start + 0.5f * wave * static_cast<float>(i) + wave * 0.5f, kFront + 20.0f * (static_cast<float>(k) + (i % 2 == 0 ? 0.0f : 0.5f))};
            const float r = 11.0f;
            const auto to = [](V2 q) { return away(q.x * 0.86f, q.y); };
            c.shaded(at, {15.0f, r}, [=](V2 q) { return to(q) - r; }, [=](V2 q) { return std::fmod(to(q) + 0.4f, 3.6f) < 1.5f ? hex(0xdff3fa) : hex(0x14508c); }, kLacquer);
        }
    const float size = std::min(150.0f, 0.44f * length);
    fish(c, {s.joint + 0.21f * length + 6.0f, kFront - 5.0f}, size, 1.0f, hex(0xfff3e6), hex(0xe43d18), 2);
    fish(c, {s.joint + 0.21f * length + 10.0f, kFront - 5.0f + 0.5f * kRound}, size, 1.0f, hex(0xf5a11e), hex(0xfff0cf), 5);
    if (length > 400.0f) {
        fish(c, {s.joint + 0.50f * length, kFront + 6.0f}, 0.9f * size, -1.0f, hex(0xf5a11e), hex(0xfff0cf), 1);
        fish(c, {s.joint + 0.50f * length, kFront + 6.0f + 0.5f * kRound}, 0.9f * size, -1.0f, hex(0xfff3e6), hex(0x20242e), 4);
    }
    rings(c, s, kSilver, hex(0xe43d18), hex(0x071a3c));
}

// ------------------------------------------------------------------------------------------- the firebird
void firebird(Canvas& c, const Stretch& s) {
    const float length = s.end - s.joint;
    const auto heat = [&](float x) { return along({{0.0f, hex(0xffe08a)}, {0.16f, hex(0xffae2e)}, {0.42f, hex(0xf2561a)}, {0.72f, hex(0xb3121f)}, {1.0f, hex(0x4a0a2c)}}, (x - s.joint) / length); };
    cover(c, s.joint, s.end, [&](V2 p) { return blend(heat(p.x), kBlack, 0.45f); }, kLacquer);
    const float step = 15.0f;
    for (int i = static_cast<int>(length / step) + 2; i >= -1; --i) { // From the back to the front, each row over the last
        const float x = s.joint + step * static_cast<float>(i), t = std::clamp((x - s.joint) / length, 0.0f, 1.0f), l = 25.0f + 13.0f * t, w = 7.6f;
        for (int k = 0; k < 6; ++k) {
            const V2 at{x, kFront + kRound / 6.0f * (static_cast<float>(k) + (((i % 2) + 2) % 2 == 0 ? 0.0f : 0.5f))};
            const bool eye = (i * 5 + k * 3 + 60) % 7 == 0 && t > 0.15f;
            const auto vane = [=](V2 q) { // Points to the butt; the root is at the front
                const float u = std::clamp((q.x + 0.35f * l) / l, 0.0f, 1.0f);
                return std::max(std::fabs(q.y) - w * std::pow(std::sin(kPi * std::pow(u, 0.72f) * 0.985f + 0.02f), 0.75f), std::fabs(q.x - 0.15f * l) - 0.5f * l);
            };
            const V2 half{0.68f * l, w + 1.5f};
            c.shape(at, half, [=](V2 q) { return vane(q) - 0.25f; }, blend(hex(0x2a0410), heat(x), 0.18f), kLacquer);
            c.shape(at, half, [=](V2 q) { return vane(q) + 0.35f; }, blend(hex(0xffc64a), heat(x), 0.25f), kLacquer);
            c.shaded(at, half, [=](V2 q) { return vane(q) + 1.25f; }, [=](V2 q) {
                const float u = (q.x + 0.35f * l) / l, barb = 0.5f + 0.5f * std::sin(std::fabs(q.y) * 2.6f - q.x * 1.9f);
                Rgb out = blend(blend(heat(x), hex(0xffd46a), 0.45f * u * u), kBlack, 0.42f * smooth(0.5f, 0.0f, u));
                out = blend(out, kBlack, 0.16f * barb);
                return std::fabs(q.y) < 0.42f ? hex(0xffe7a4) : out;
            }, kLacquer);
            if (eye) {
                const V2 m{at.x + 0.36f * l, at.y};
                for (const auto& [r, colour] : {std::pair{4.6f, hex(0xffd766)}, {3.6f, hex(0x0e7f86)}, {2.3f, hex(0x101c5a)}, {1.0f, hex(0x9ff4ff)}})
                    c.shape(m, {1.25f * r, r}, [r = r](V2 q) { return away(q.x * 0.8f, q.y) - r; }, colour, r > 4.0f ? kGilt : kLacquer);
            }
        }
    }
    rings(c, s, kPaleGold, hex(0xb3121f), hex(0x2a0410));
}

// ------------------------------------------------------------------------------------------- slipstream
void slipstream(Canvas& c, const Stretch& s) {
    const float length = s.end - s.joint;
    cover(c, s.joint, s.end, [&](V2 p) { return blend(hex(0xf3f5f8), hex(0xcfd6e0), mist(p, 80.0f, 2, 3, 140)); }, kLacquer);
    struct Blade {
        float from, to, y0, y1, wide;
        Rgb colour;
        uint8_t finish = kLacquer;
    };
    const Blade blades[]{ // On one side only, thin in front and broad behind, all leaning the same way
        {0.02f, 1.20f, -34.0f, 22.0f, 46.0f, hex(0x14161c)}, {0.10f, 1.15f, -20.0f, 24.0f, 22.0f, hex(0x0a7f86)}, {0.20f, 1.12f, -13.0f, 27.0f, 11.0f, hex(0x2fd6cf)}, {0.06f, 0.96f, -29.0f, 4.0f, 7.0f, hex(0xff6a1f)},
        {0.30f, 1.10f, -24.0f, 1.0f, 5.0f, hex(0xffb03a)}, {0.42f, 1.10f, 0.0f, 33.0f, 4.0f, kWhite}, {0.0f, 0.62f, 8.0f, -26.0f, 2.2f, hex(0x9aa2ae), kMetal}, {0.12f, 0.80f, -39.0f, -14.0f, 2.6f, hex(0xc9ccd4), kMetal}};
    for (const Blade& b : blades)
        c.paint(s.joint, s.end, [&](V2 p) {
            const float t = ((p.x - s.joint) / length - b.from) / (b.to - b.from);
            if (t < 0.0f || t > 1.0f) return 0.0f;
            const float ease = t * t * (3.0f - 2.0f * t), half = 0.5f * b.wide * std::pow(t, 0.8f);
            return std::clamp(0.5f + (half - std::fabs(wrapped(p.y - kFront - b.y0 - (b.y1 - b.y0) * ease))) / c.pixel(), 0.0f, 1.0f);
        }, [&](V2) { return b.colour; }, b.finish);
    for (int i = 0; i < 26; ++i) { // Sparks thrown off its back
        const float x = s.joint + length * (0.05f + 0.75f * chance(i, 1, 150)), r = 0.7f + 2.2f * chance(i, 2, 150), t = (x - s.joint) / length;
        const V2 at{x, kFront + 14.0f - 30.0f * (1.0f - t) + 24.0f * (chance(i, 3, 150) - 0.5f)};
        c.shape(at, {3.4f * r, r}, [r](V2 q) { return (std::fabs(q.x + 1.2f * q.y) * 0.3f + std::fabs(q.y)) - r * 0.8f; }, i % 3 == 0 ? hex(0xff6a1f) : i % 3 == 1 ? hex(0x0a7f86) : hex(0x14161c), kLacquer);
    }
    rings(c, s, hex(0x24262c), hex(0xff6a1f), hex(0x14161c));
}

// ------------------------------------------------------------------------------------------- leaded glass
void stainedGlass(Canvas& c, const Stretch& s) {
    const Rgb lead = hex(0x121318);
    cover(c, s.joint, s.end, [&](V2 p) {
        const Cell k = cells(p, 15.0f, 5, 160);
        constexpr std::array<uint32_t, 6> kPane{0x1656c4, 0x0f8a78, 0x2a2fa8, 0x1d9fd6, 0x5a2bb0, 0x0c6f9c};
        const Rgb pane = hex(kPane[static_cast<std::size_t>(k.id * 7 % 6)]);
        const float light = mist(p, 9.0f, 9, 3, 161);
        return blend(blend(blend(pane, kBlack, 0.30f), blend(pane, kWhite, 0.42f), light), lead, smooth(1.35f, 0.75f, k.edge));
    }, kLacquer);
    const float gap = std::max(62.0f, 74.0f * s.trim), begin = s.joint + 24.0f * s.trim, last = s.end - 42.0f * s.trim;
    const int n = std::max(1, static_cast<int>((last - begin) / gap));
    for (int i = 0; i < n; ++i)
        for (int side = 0; side < 2; ++side) { // Rose windows, one row the half of a step behind the other
            const V2 at{begin + (last - begin) * (static_cast<float>(i) + (side == 0 ? 0.5f : 1.0f)) / static_cast<float>(n), kFront + 0.5f * kRound * static_cast<float>(side)};
            if (side == 1 && i == n - 1) continue;
            constexpr float kR = 18.0f;
            const Rgb outer = i % 2 == 0 ? hex(0xd81f3a) : hex(0xf28a1c), inner = i % 2 == 0 ? hex(0xffb52e) : hex(0xd81f3a);
            c.shape(at, {kR + 1.6f, kR + 1.6f}, [](V2 q) { return away(q.x, q.y) - kR - 1.6f; }, hex(0xe2b752), kMetal);
            c.shaded(at, {kR, kR}, [](V2 q) { return away(q.x, q.y) - kR; }, [=](V2 q) {
                const float r = away(q.x, q.y), a = std::atan2(q.y, q.x) / (2.0f * kPi) * 8.0f, in = std::fabs(a - std::round(a)); // 0 on a petal's middle, 0.5 between two
                const float petal = 14.6f * std::sqrt(std::max(0.0f, std::cos(kPi * in))) - r, heart = r - 5.0f, spoke = (0.5f - in) * r * 0.785f;
                const float line = std::min({std::fabs(petal), std::fabs(heart), r > 5.0f && petal > 0.0f ? 9.0f : spoke, kR - r + 0.4f});
                const Rgb pane = heart < 0.0f ? hex(0xfff0b8) : petal > 0.0f ? blend(inner, outer, smooth(5.0f, 14.0f, r)) : hex(0x173f9e);
                const Rgb lit = blend(blend(pane, kBlack, 0.18f), blend(pane, kWhite, 0.45f), std::clamp(0.5f - q.y / kR * 0.5f, 0.0f, 1.0f));
                return blend(lit, lead, smooth(1.0f, 0.5f, line));
            }, kLacquer);
        }
    rings(c, s, hex(0xe2b752), hex(0x173f9e), lead);
}

struct Entry {
    std::string_view id;
    void (*paint)(Canvas&, const Stretch&);
    bool front;
    Rgb colour;
};
constexpr std::array kAll{
    Entry{"river", river, false, hex(0x0a92a8)},        Entry{"slipstream", slipstream, false, hex(0xff6a1f)}, Entry{"steel", foldedSteel, false, hex(0x6a50b4)}, Entry{"seams", goldenSeams, true, hex(0xc98f2a)},
    Entry{"koi", twoKoi, false, hex(0x135088)},         Entry{"glass", stainedGlass, false, hex(0xd81f3a)},    Entry{"space", deepSpace, true, hex(0x7b2fe0)},    Entry{"firebird", firebird, false, hex(0xf2561a)},
};
const Entry* entry(std::string_view id) {
    for (const Entry& e : kAll)
        if (e.id == id) return &e;
    return nullptr;
}

} // namespace

bool inGallery(std::string_view style) { return entry(style) != nullptr; }
bool galleryFront(std::string_view style) {
    const Entry* e = entry(style);
    return e && e->front;
}
void paintGallery(Canvas& c, std::string_view style, const Stretch& cue) {
    if (const Entry* e = entry(style)) e->paint(c, cue);
}
Rgb galleryColour(std::string_view style) {
    const Entry* e = entry(style);
    return e ? e->colour : Rgb{};
}

} // namespace snooker::cues
