#include "app/cues/cue_art.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <span>

namespace snooker::cues {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kRound = 80.0f; // Once round the handle, in the painter's millimetres
constexpr float kFront = 50.0f; // Of those, the line that faces the player in the menus; patterns have a row on it

struct V2 {
    float x = 0.0f, y = 0.0f; // Along the handle, and round it
};

constexpr Rgb hex(uint32_t c) {
    return {static_cast<uint8_t>(c >> 16), static_cast<uint8_t>(c >> 8), static_cast<uint8_t>(c)};
}
constexpr Rgb kAsh = hex(0xe5cd9c), kAshGrain = hex(0xa9813f);
constexpr Rgb kSteel = hex(0xc9ccd4), kSilver = hex(0xb9bcc6), kGold = hex(0xd6b062), kPaleGold = hex(0xf1d483);

float wrapped(float y) { return y - kRound * std::round(y / kRound); } // The nearer way round

// Where everything goes, in millimetres from the joint.
struct Layout {
    float length = 0.0f;
    float joint = 0.0f;                      // Steel
    float fore0 = 0.0f, fore1 = 0.0f;        // Forearm, or the splice of a snooker cue
    float wrap0 = 0.0f, wrap1 = 0.0f;        // None at snooker
    float sleeve0 = 0.0f, sleeve1 = 0.0f;
    float cap = 0.0f;
    float ring = 0.0f;                       // Width
    bool splice = false;
};
constexpr Layout kPool{715, 13, 24, 305, 316, 500, 511, 662, 673, 11, false};
constexpr Layout kJumpHandle{572, 13, 24, 210, 221, 360, 371, 522, 533, 11, false};
constexpr Layout kSnookerHandle{405, 0, 0, 165, 165, 165, 173, 365, 373, 8, true};
constexpr Layout kSmall{290, 7, 13, 117, 124, 192, 199, 262, 269, 7, false}; // For the menus
constexpr Layout kSmallSnooker{290, 0, 0, 120, 120, 120, 127, 262, 269, 7, true};

// A picture to paint on in millimetres. Whatever crosses the seam comes in again on the other side.
class Canvas {
public:
    Canvas(float length, int w, int h)
        : pic{w, h, std::vector<uint8_t>(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4)},
          sx(length / static_cast<float>(w)), sy(kRound / static_cast<float>(h)), px(0.5f * (sx + sy)) {}

    Picture pic;

    // `cover(p)` in 0..1 for each pixel between x0 and x1, painted with `colour(p)`.
    template <class Cover, class Colour> void paint(float x0, float x1, Cover cover, Colour colour, uint8_t finish) {
        const int c0 = std::max(0, static_cast<int>(std::floor(x0 / sx)) - 1), c1 = std::min(pic.w, static_cast<int>(std::ceil(x1 / sx)) + 1);
        for (int row = 0; row < pic.h; ++row)
            for (int c = c0; c < c1; ++c) put(c, row, cover, colour, finish);
    }
    // A shape by its distance (negative inside), about `at`: `distance(q)` with q from there.
    template <class Distance> void shape(V2 at, V2 half, Distance distance, Rgb colour, uint8_t finish) {
        const int c0 = std::max(0, static_cast<int>(std::floor((at.x - half.x) / sx)) - 1);
        const int c1 = std::min(pic.w, static_cast<int>(std::ceil((at.x + half.x) / sx)) + 1);
        const int rows = std::min(pic.h, static_cast<int>(2.0f * half.y / sy) + 4);
        const int r0 = static_cast<int>(std::floor((at.y - half.y) / sy)) - 1;
        const auto cover = [&](V2 p) { return std::clamp(0.5f - distance(V2{p.x - at.x, wrapped(p.y - at.y)}) / px, 0.0f, 1.0f); };
        for (int i = 0; i < rows; ++i) {
            const int row = ((r0 + i) % pic.h + pic.h) % pic.h;
            for (int c = c0; c < c1; ++c) put(c, row, cover, [&](V2) { return colour; }, finish);
        }
    }
    void band(float x0, float x1, Rgb colour, uint8_t finish) {
        const auto cover = [&](V2 p) { return std::clamp(0.5f + std::min(p.x - x0, x1 - p.x) / px, 0.0f, 1.0f); };
        paint(x0, x1, cover, [&](V2) { return colour; }, finish);
    }

    float pixel() const { return px; }

private:
    float sx, sy, px;

    template <class Cover, class Colour> void put(int c, int row, Cover& cover, Colour&& colour, uint8_t finish) {
        const V2 p{(static_cast<float>(c) + 0.5f) * sx, (static_cast<float>(row) + 0.5f) * sy};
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
float toSegment(V2 p, V2 a, V2 b) {
    const float px = p.x - a.x, py = p.y - a.y, bx = b.x - a.x, by = b.y - a.y;
    const float h = std::clamp((px * bx + py * by) / std::max(1e-9f, bx * bx + by * by), 0.0f, 1.0f);
    return std::hypot(px - bx * h, py - by * h);
}

float toPolygon(V2 p, std::span<const V2> v) { // Negative inside
    float d = 1e9f;
    bool in = false;
    for (std::size_t i = 0, j = v.size() - 1; i < v.size(); j = i++) {
        d = std::min(d, toSegment(p, v[i], v[j]));
        if ((v[i].y > p.y) != (v[j].y > p.y) && p.x < (v[j].x - v[i].x) * (p.y - v[i].y) / (v[j].y - v[i].y) + v[i].x) in = !in;
    }
    return in ? -d : d;
}

void polygon(Canvas& c, V2 at, float k, std::span<const V2> v, Rgb colour, uint8_t finish) {
    V2 half{};
    for (const V2& p : v) half = {std::max(half.x, std::fabs(p.x) * k), std::max(half.y, std::fabs(p.y) * k)};
    c.shape(at, half, [&](V2 q) { return toPolygon({q.x / k, q.y / k}, v) * k; }, colour, finish);
}

void diamond(Canvas& c, V2 at, float w, float h, Rgb colour, uint8_t finish = kLacquer) {
    const float n = std::hypot(w, h);
    c.shape(at, {w, h}, [&](V2 q) { return (std::fabs(q.x) * h + std::fabs(q.y) * w - w * h) / n; }, colour, finish);
}

void bolt(Canvas& c, V2 at, float k, Rgb colour) {
    static constexpr V2 v[] = {{0, -40}, {26, -6}, {12, -6}, {42, 40}, {-20, -12}, {-2, -12}, {-24, -40}};
    polygon(c, at, k, v, colour, kLacquer);
}

void crown(Canvas& c, V2 at, float k, Rgb colour) {
    static constexpr V2 v[] = {{-24, 24}, {-24, -14}, {-12, 0}, {0, -26}, {12, 0}, {24, -14}, {24, 24}};
    polygon(c, at, k, v, colour, kMetal);
}

// Two brush strokes, as short straight pieces.
const std::array<std::vector<V2>, 3>& cloudStrokes() {
    static const std::array<std::vector<V2>, 3> strokes = [] {
        struct Curve { V2 by, to; }; // Both from where the last one ended
        const auto draw = [](V2 at, std::initializer_list<Curve> curves) {
            std::vector<V2> out{at};
            for (const Curve& q : curves) {
                for (int i = 1; i <= 6; ++i) {
                    const float t = static_cast<float>(i) / 6.0f, a = 2.0f * t * (1.0f - t), b = t * t;
                    out.push_back({at.x + a * q.by.x + b * q.to.x, at.y + a * q.by.y + b * q.to.y});
                }
                at = {at.x + q.to.x, at.y + q.to.y};
            }
            return out;
        };
        std::array<std::vector<V2>, 3> s{
            draw({-34, 10}, {{{-12, -2}, {-9, -12}}, {{4, -10}, {14, -5}}, {{2, -14}, {16, -13}}, {{13, 1}, {13, 13}}, {{12, -8}, {20, 2}}, {{6, 12}, {-8, 15}}}),
            draw({-12, 2}, {{{-1, -8}, {6, -8}}, {{7, 1}, {5, 8}}, {{-3, 4}, {-7, 1}}}),
            draw({14, 6}, {{{0, -6}, {6, -5}}})};
        s[0].push_back(s[0].front());
        return s;
    }();
    return strokes;
}

void cloud(Canvas& c, V2 at, float k, Rgb colour, uint8_t finish = kLacquer) {
    const float half = 0.5f * std::max(3.4f * k, 1.4f * c.pixel());
    c.shape(at, {48.0f * k, 26.0f * k}, [&](V2 q) {
        float d = 1e9f;
        for (const auto& s : cloudStrokes())
            for (std::size_t i = 1; i < s.size(); ++i) d = std::min(d, toSegment({q.x / k, q.y / k}, s[i - 1], s[i]));
        return d * k - half;
    }, colour, finish);
}

void flower(Canvas& c, V2 at, float k, Rgb petal, Rgb heart, uint8_t finish = kLacquer) {
    c.shape(at, {21.0f * k, 21.0f * k}, [&](V2 q) {
        float d = 1e9f;
        for (int i = 0; i < 5; ++i) {
            const float a = static_cast<float>(i) * 2.0f * kPi / 5.0f, cs = std::cos(a), sn = std::sin(a);
            const float x = (q.x * cs + q.y * sn) / k, y = (-q.x * sn + q.y * cs) / k + 10.5f;
            d = std::min(d, (std::hypot(x / 7.0f, y / 10.0f) - 1.0f) * 7.0f * k);
        }
        return d;
    }, petal, finish);
    c.shape(at, {5.0f * k, 5.0f * k}, [&](V2 q) { return std::hypot(q.x, q.y) - 5.0f * k; }, heart, kLacquer);
}

// A long point lying along the cue: `tip` is its sharp end, `base` where it is `width` wide.
void point(Canvas& c, float tip, float base, float y, float width, Rgb colour, uint8_t finish) {
    const float len = base - tip, half = 0.5f * width, n = std::hypot(len, half);
    c.shape({tip, y}, {len, half + 1.0f}, [&](V2 q) { return std::max((std::fabs(q.y) * len - q.x * half) / n, q.x - len); }, colour, finish);
}

// Between two slanting cuts through the cue: straight from every side.
struct Cut {
    float at, slant;
    float operator()(float y) const { return at + slant * std::cos(2.0f * kPi * y / kRound); }
};
void between(Canvas& c, Cut a, Cut b, float x0, float x1, Rgb colour) {
    const float px = c.pixel() * 1.3f;
    const auto cover = [&](V2 p) {
        const float in = std::min({p.x - a(p.y), b(p.y) - p.x, p.x - x0, x1 - p.x});
        return std::clamp(0.5f + in / px, 0.0f, 1.0f);
    };
    c.paint(x0, x1, cover, [&](V2) { return colour; }, kLacquer);
}

// ------------------------------------------------------------------------------------------- surfaces
float noise(float x, int y, int rows) { // Value noise along x, one row at a time
    const auto at = [&](int i) {
        uint32_t n = static_cast<uint32_t>(i) * 374761393u + static_cast<uint32_t>(((y % rows) + rows) % rows) * 668265263u;
        n = (n ^ (n >> 13)) * 1274126177u;
        return static_cast<float>((n ^ (n >> 16)) & 0xffffu) / 65535.0f;
    };
    const float f = std::floor(x), t = x - f;
    return at(static_cast<int>(f)) + (at(static_cast<int>(f) + 1) - at(static_cast<int>(f))) * t * t * (3.0f - 2.0f * t);
}

// Fine streaks along the wood.
void grain(Canvas& c, float x0, float x1, Rgb colour, float strength) {
    constexpr int kRows = 64;
    const auto cover = [&](V2 p) {
        const float row = p.y / kRound * kRows, f = row - std::floor(row);
        const int r = static_cast<int>(std::floor(row));
        const float n = noise(p.x / 38.0f, r, kRows) * (1.0f - f) + noise(p.x / 38.0f, r + 1, kRows) * f;
        const float broad = 0.5f + 0.5f * std::sin(2.0f * kPi * (3.0f * p.y / kRound + 0.25f * std::sin(p.x / 47.0f)));
        return strength * std::clamp((n - 0.42f) * 2.6f + 0.35f * broad, 0.0f, 1.0f);
    };
    c.paint(x0, x1, cover, [&](V2) { return colour; }, kLacquer);
}

// Thread wound round: fine slanting lines.
void thread(Canvas& c, float x0, float x1, Rgb colour, Rgb fleck, float strength, uint8_t finish) {
    c.band(x0, x1, colour, finish);
    const float step = std::max(3.2f, 3.0f * c.pixel());
    const int turns = std::max(1, static_cast<int>(std::lround((x1 - x0) / step)));
    const float pitch = (x1 - x0) / static_cast<float>(turns);
    const auto cover = [&](V2 p) {
        if (p.x < x0 || p.x > x1) return 0.0f;
        const float t = (p.x - x0) / pitch + p.y / kRound; // One step along for each time round
        return strength * std::max(0.0f, std::cos(2.0f * kPi * t));
    };
    c.paint(x0, x1, cover, [&](V2) { return fleck; }, finish);
}

Rgb blend(Rgb a, Rgb b, float t) {
    const auto m = [t](uint8_t x, uint8_t y) { return static_cast<uint8_t>(std::lround(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t)); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
}

// ------------------------------------------------------------------------------------------- the styles
struct Look {
    Rgb base, wrap, fleck;
    float fleckStrength;
    Rgb ring, ring2;
    Rgb cap = hex(0x1a1a1d);
    bool metalRings = true;
    bool metalWrap = false;
    Rgb grain{};
    float grainStrength = 0.0f;
};

constexpr std::array<Look, kStyles> kLooks{{
    /* house      */ {hex(0x2a1a12), hex(0x131315), hex(0xffffff), 0.10f, kGold, hex(0x5a4520), hex(0x1a1a1d), true, false, hex(0x0c0705), 0.70f},
    /* bluestain  */ {hex(0x2c4f86), hex(0x1b2230), hex(0xffffff), 0.16f, kSilver, hex(0x55575e), hex(0x1a1a1d), true, false, hex(0x14284a), 0.60f},
    /* honey      */ {hex(0xc98a45), hex(0x33241a), hex(0xffd9a0), 0.16f, kSilver, hex(0x55575e), hex(0x1a1a1d), true, false, hex(0x7a4517), 0.55f},
    /* harbour    */ {hex(0x12347c), hex(0x101422), hex(0xffffff), 0.12f, kSilver, hex(0x55575e), hex(0x101422), true, false, hex(0x0a1c48), 0.55f},
    /* rosewood   */ {hex(0x701a12), hex(0x3a0c0c), hex(0xffc9a0), 0.14f, kGold, hex(0x5a4520), hex(0x220807), true, false, hex(0x2e0805), 0.70f},
    /* ember      */ {hex(0x6b1414), hex(0xf1ede2), hex(0x6e1414), 0.40f, hex(0xe8d9a8), hex(0x6b5a2c), hex(0x1a1a1d), true, false, hex(0x2c0606), 0.45f},
    /* jade       */ {hex(0x17171b), hex(0x0b3d2e), hex(0xf0ebd2), 0.24f, kGold, hex(0x5a4520)},
    /* glacier    */ {hex(0xe9eef6), hex(0xc7d0df), hex(0x1f4fd0), 0.25f, hex(0x1f4fd0), hex(0x112c78), hex(0x1f4fd0), false},
    /* carbon     */ {hex(0x1d1e22), hex(0x0e0e10), hex(0xffffff), 0.08f, hex(0xee4d18), hex(0x3a1408)},
    /* porcelain  */ {hex(0xf4f6f8), hex(0x1a3f9c), hex(0xffffff), 0.24f, hex(0x1a3f9c), hex(0xf4f6f8), hex(0x12307c), false},
    /* lacquer    */ {hex(0xa01420), hex(0x17110f), hex(0xe9bd55), 0.28f, hex(0xe9bd55), hex(0x6b1a14)},
    /* nightdrive */ {hex(0x7b3ff2), hex(0x14112a), hex(0x19c8ff), 0.34f, hex(0x17171b), hex(0x19c8ff), hex(0x1a1a1d), false},
    /* voltage    */ {hex(0x17171b), hex(0xf6e019), hex(0x1a1a00), 0.34f, hex(0xf6e019), hex(0x17171b), hex(0x1a1a1d), false},
    /* orchid     */ {hex(0x3d1670), hex(0x1d0e33), hex(0xd6b062), 0.40f, kGold, hex(0x2a0f4e)},
    /* crown      */ {hex(0x121214), hex(0xd9aa4c), hex(0x5a3a08), 0.45f, kPaleGold, hex(0x4a3408), hex(0xc9983a), true, true},
}};

enum Id : int { House, BlueStain, Honey, Harbour, Rosewood, Ember, Jade, Glacier, Carbon, Porcelain, Lacquer, NightDrive, Voltage, Orchid, Crown };

// `n` places from a to b, clear of both ends, the same distance apart.
template <class F> void along(float a, float b, float gap, F f) {
    const int n = std::max(1, static_cast<int>(std::lround((b - a) / gap)));
    const float step = (b - a) / static_cast<float>(n);
    for (int i = 0; i < n; ++i) f(a + step * (static_cast<float>(i) + 0.5f), i);
}

struct Veneer {
    Rgb colour;
    uint8_t finish = kLacquer;
};

// Four long points between four shorter ones, each with its veneers from the outside in.
void points(Canvas& c, float x0, float x1, std::initializer_list<Veneer> longer, std::initializer_list<Veneer> shorter) {
    const float len = x1 - x0;
    for (int i = 0; i < 4; ++i) {
        const float y = kRound * (static_cast<float>(i) + 0.5f) / 4.0f;
        float n = 0.0f;
        for (const Veneer& v : longer) point(c, x0 + len * (0.04f + 0.05f * n), x1, y, 19.0f - 3.4f * n, v.colour, v.finish), n += 1.0f;
        n = 0.0f;
        for (const Veneer& v : shorter) point(c, x0 + len * (0.38f + 0.05f * n), x1, y + kRound / 8.0f, 13.0f - 3.4f * n, v.colour, v.finish), n += 1.0f;
    }
}

// Rows round the cue, every other place turned by half a row.
template <class F> void scatter(float a, float b, float gap, int rows, F f) {
    along(a, b, gap, [&](float x, int i) {
        for (int r = 0; r < rows; ++r) f(V2{x, kFront + kRound * (static_cast<float>(r) + (i % 2 == 0 ? 0.0f : 0.5f)) / static_cast<float>(rows)}, i + r);
    });
}

template <class F> void ringOf(float a, float b, float gap, int rows, F f) { // The same, in straight rows
    along(a, b, gap, [&](float x, int) {
        for (int r = 0; r < rows; ++r) f(V2{x, kFront + kRound * static_cast<float>(r) / static_cast<float>(rows)});
    });
}

void forearm(Canvas& c, int style, float a, float b) {
    const Rgb gold = hex(0xf8b53a), black = hex(0x17171b), ivory = hex(0xf3efe2);
    switch (style) {
        case Ember:
            points(c, a, b, {{gold, kMetal}, {black}, {ivory}}, {{gold, kMetal}, {black}});
            break;
        case Jade:
            points(c, a, b, {{hex(0x1c8a63)}, {ivory}, {hex(0x0b4a36)}}, {{hex(0x1c8a63)}, {ivory}});
            break;
        case Glacier: {
            const float m = 0.5f * (a + b);
            between(c, {a - 60.0f, 0.0f}, {m, 18.0f}, a, b, hex(0x1f4fd0));
            between(c, {m + 9.0f, 18.0f}, {m + 20.0f, 18.0f}, a, b, hex(0x58b1ee));
            break;
        }
        case Carbon: {
            const auto weave = [&](V2 p) {
                const float u = p.x / 8.0f, v = p.y / 8.0f;
                const bool over = ((static_cast<int>(std::floor(u)) + static_cast<int>(std::floor(v))) & 1) == 0;
                const float fibre = over ? u - std::floor(u) : v - std::floor(v);
                return (over ? 0.22f : 0.10f) * std::sin(kPi * fibre);
            };
            c.paint(a, b, weave, [](V2) { return Rgb{255, 255, 255}; }, kLacquer);
            const float m = a + 0.45f * (b - a);
            between(c, {m, -16.0f}, {m + 15.0f, -16.0f}, a, b, hex(0xee4d18));
            between(c, {m + 21.0f, -16.0f}, {m + 26.0f, -16.0f}, a, b, hex(0xee4d18));
            break;
        }
        case Porcelain:
            scatter(a + 4.0f, b, 27.0f, 2, [&](V2 p, int i) { cloud(c, p, 0.34f, hex(0x1a3f9c)), flower(c, {p.x, p.y + kRound / 4.0f}, i % 2 == 0 ? 0.26f : 0.34f, hex(0x2f62c8), hex(0x12307c)); });
            break;
        case Lacquer:
            scatter(a + 4.0f, b, 36.0f, 2, [&](V2 p, int) { cloud(c, p, 0.46f, hex(0xe9bd55), kMetal), flower(c, {p.x, p.y + kRound / 4.0f}, 0.34f, hex(0xe9bd55), hex(0xa01420), kMetal); });
            break;
        case NightDrive: {
            int i = 0;
            along(a, b, 24.0f, [&](float x, int) {
                const float w = 0.5f + 0.45f * static_cast<float>(i++);
                between(c, {x - w * 0.5f, -10.0f}, {x + w * 0.5f, -10.0f}, a, b, hex(0xffd9f4));
            });
            break;
        }
        case Voltage:
            scatter(a, b, 33.0f, 3, [&](V2 p, int) { bolt(c, p, 0.33f, hex(0xf6e019)); });
            break;
        case Orchid:
            points(c, a, b, {{kGold, kMetal}, {hex(0x5b2a9b)}, {hex(0xf0e4ff)}}, {{kGold, kMetal}, {hex(0x5b2a9b)}});
            along(a + 0.45f * (b - a), b, 34.0f, [&](float x, int) {
                for (int r = 0; r < 4; ++r) flower(c, {x, kRound * static_cast<float>(r) / 4.0f}, 0.38f, hex(0xe58ac9), kGold);
            });
            break;
        case Crown:
            points(c, a, b, {{kPaleGold, kMetal}, {hex(0x121214)}, {hex(0xd9aa4c), kMetal}}, {});
            along(a + 0.35f * (b - a), b, 38.0f, [&](float x, int) {
                for (int r = 0; r < 4; ++r) diamond(c, {x, kRound * static_cast<float>(r) / 4.0f}, 11.0f, 6.5f, kPaleGold, kMetal), diamond(c, {x, kRound * static_cast<float>(r) / 4.0f}, 4.5f, 2.8f, hex(0xc81e2a));
            });
            break;
        default: break; // Plain wood
    }
}

void sleeve(Canvas& c, int style, float a, float b) {
    switch (style) {
        case Ember:
            ringOf(a, b, 30.0f, 4, [&](V2 p) { diamond(c, p, 9.0f, 9.0f, hex(0xf8b53a), kMetal), diamond(c, p, 5.0f, 5.0f, hex(0x17171b)); });
            break;
        case Jade:
            ringOf(a, b, 30.0f, 4, [&](V2 p) { diamond(c, p, 8.5f, 9.0f, hex(0x1c8a63)), diamond(c, p, 3.6f, 3.8f, hex(0xf3efe2)); });
            break;
        case Glacier: {
            const float m = 0.5f * (a + b);
            between(c, {m - 22.0f, 18.0f}, {m + 22.0f, 18.0f}, a, b, hex(0x1f4fd0));
            break;
        }
        case Carbon: {
            const float m = 0.5f * (a + b) - 10.0f;
            between(c, {m, -16.0f}, {m + 22.0f, -16.0f}, a, b, hex(0xee4d18));
            between(c, {m + 28.0f, -16.0f}, {m + 34.0f, -16.0f}, a, b, hex(0xee4d18));
            break;
        }
        case Porcelain: scatter(a, b, 36.0f, 2, [&](V2 p, int) { cloud(c, p, 0.44f, hex(0x1a3f9c)); }); break;
        case Lacquer: ringOf(a, b, 32.0f, 3, [&](V2 p) { flower(c, p, 0.60f, hex(0xe9bd55), hex(0xa01420), kMetal); }); break;
        case NightDrive:
            along(a, b, 24.0f, [&](float x, int) { between(c, {x - 1.6f, -10.0f}, {x + 1.6f, -10.0f}, a, b, hex(0xe2faff)); });
            break;
        case Voltage: scatter(a, b, 36.0f, 3, [&](V2 p, int) { bolt(c, p, 0.31f, hex(0xf6e019)); }); break;
        case Orchid: ringOf(a, b, 32.0f, 3, [&](V2 p) { flower(c, p, 0.60f, hex(0xe58ac9), kGold); }); break;
        case Crown: ringOf(a, b, 32.0f, 3, [&](V2 p) { crown(c, {p.x, p.y}, 0.46f, kPaleGold); }); break;
        default: break;
    }
}

Picture paint(int style, const Layout& l, int width) {
    const Look& k = kLooks[static_cast<std::size_t>(style)];
    Canvas c(l.length, width, width / 8);
    const uint8_t rings = k.metalRings ? kMetal : kLacquer;
    const auto everywhere = [](V2) { return 1.0f; };
    const auto sunset = [&](V2 p) { // Pink to violet to cyan, along the whole handle
        const float t = p.x / l.length;
        return t < 0.5f ? blend(hex(0xff3fa4), hex(0x7b3ff2), t * 2.0f) : blend(hex(0x7b3ff2), hex(0x19c8ff), t * 2.0f - 1.0f);
    };
    if (style == NightDrive) c.paint(0.0f, l.length, everywhere, sunset, kLacquer);
    else c.paint(0.0f, l.length, everywhere, [&](V2) { return k.base; }, kLacquer);
    if (k.grainStrength > 0.0f) grain(c, 0.0f, l.length, k.grain, k.grainStrength);

    if (l.splice) { // Ash, with four points of the handle running up into it
        c.band(l.fore0 - 5.0f, l.fore1, kAsh, kLacquer);
        grain(c, l.fore0, l.fore1, kAshGrain, 0.40f);
        const bool light = style == Ember || style == Glacier; // Their thread would be lost on the ash
        const Rgb wood = light ? (style == Ember ? k.base : hex(0x1f4fd0)) : k.wrap;
        const Rgb edge = style == Crown ? hex(0x121214) : style == Porcelain ? hex(0xf4f6f8) : k.ring;
        const float len = l.fore1 - l.fore0;
        for (int i = 0; i < 4; ++i) {
            const float y = kRound * (static_cast<float>(i) + 0.5f) / 4.0f;
            point(c, l.fore0 + len * 0.06f, l.fore1, y, 26.0f, edge, style == Porcelain || style == Crown ? kLacquer : rings);
            point(c, l.fore0 + len * 0.14f, l.fore1, y, 22.5f, wood, style == Crown ? kMetal : kLacquer);
        }
    } else {
        forearm(c, style, l.fore0, l.fore1);
        thread(c, l.wrap0, l.wrap1, k.wrap, k.fleck, k.fleckStrength, k.metalWrap ? kMetal : kWrap);
    }
    sleeve(c, style, l.sleeve0, l.sleeve1);
    c.band(l.cap, l.length + 5.0f, k.cap, style == Crown ? kMetal : kLacquer);
    if (l.joint > 0.0f) c.band(-5.0f, l.joint, kSteel, kMetal);
    const auto ring = [&](float x) {
        c.band(x, x + l.ring, k.ring, rings);
        c.band(x + l.ring * 0.36f, x + l.ring * 0.62f, k.ring2, rings);
    };
    if (l.joint > 0.0f) ring(l.joint);
    ring(l.fore1);
    if (l.wrap1 > l.wrap0) ring(l.wrap1);
    ring(l.sleeve1);
    return std::move(c.pic);
}

int known(int style) { return style < 0 || style >= kStyles ? 0 : style; }

} // namespace

Picture paintHandle(int style, Type type, int width) {
    return paint(known(style), type == Type::Snooker ? kSnookerHandle : type == Type::Jump ? kJumpHandle : kPool, width);
}

Picture paintAsh(int width) {
    Canvas c(1030.0f, width, width / 8);
    c.paint(0.0f, 1030.0f, [](V2) { return 1.0f; }, [](V2) { return kAsh; }, kLacquer);
    grain(c, 0.0f, 1030.0f, kAshGrain, 0.40f);
    const Rgb line = blend(kAsh, kAshGrain, 0.75f);
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i < 17; ++i) // They point to the tip
            c.shape({40.0f + 60.0f * static_cast<float>(i), kFront + 0.5f * kRound * static_cast<float>(side)}, {30.0f, 11.0f},
                    [](V2 q) { return toSegment({q.x, std::fabs(q.y)}, {-14.0f, 0.0f}, {28.0f, 9.0f}) - 1.0f; }, line, kLacquer);
    return std::move(c.pic);
}

Rgb mainColour(int style) { return kLooks[static_cast<std::size_t>(known(style))].base; }

Rgb glowColour(int style) {
    const Look& k = kLooks[static_cast<std::size_t>(known(style))];
    for (const Rgb& c : {k.base, k.wrap, k.ring})
        if (std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}) > 30) return c;
    return k.ring;
}

Picture sideView(int style, Type type, int width) {
    const Picture skin = paint(known(style), type == Type::Snooker ? kSmallSnooker : kSmall, width * 2);
    Picture out{width, width / 8, std::vector<uint8_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(width / 8) * 4)};
    const float mid = 0.5f * static_cast<float>(out.h);
    for (int x = 0; x < out.w; ++x) {
        const float along = (static_cast<float>(x) + 0.5f) / static_cast<float>(out.w);
        const float r = mid * (0.74f + 0.24f * along); // It widens towards the end
        for (int y = 0; y < out.h; ++y) {
            const float off = (static_cast<float>(y) + 0.5f - mid);
            const float cover = std::clamp(r - std::fabs(off) + 0.5f, 0.0f, 1.0f);
            if (cover <= 0.0f) continue;
            const float n = std::clamp(off / r, -0.999f, 0.999f);
            // Four samples of the skin: it runs together towards the edges
            float rgb[3]{}, finish = 0.0f;
            for (int k = 0; k < 4; ++k) {
                const float m = std::clamp((off + (static_cast<float>(k / 2) - 0.5f) * 0.5f) / r, -0.999f, 0.999f);
                const float turn = std::asin(m) / (2.0f * kPi) + kFront / kRound;
                const auto row = static_cast<std::size_t>(static_cast<int>(turn * static_cast<float>(skin.h)) % skin.h);
                const auto col = static_cast<std::size_t>(x * 2 + k % 2);
                const uint8_t* s = &skin.rgba[(row * static_cast<std::size_t>(skin.w) + col) * 4];
                for (int i = 0; i < 3; ++i) rgb[i] += 0.25f * static_cast<float>(s[i]);
                finish += 0.25f * static_cast<float>(s[3]) / 255.0f;
            }
            const float body = 0.42f + 0.62f * std::sqrt(1.0f - n * n) - 0.24f * n; // Light from above
            const float shine = std::exp(-(n + 0.45f) * (n + 0.45f) * 42.0f) * (std::fabs(finish - 0.5f) < 0.25f ? 0.10f : finish > 0.75f ? 0.55f : 0.42f);
            const float under = finish > 0.75f ? 0.30f * std::exp(-(n - 0.55f) * (n - 0.55f) * 60.0f) : 0.0f; // Metal mirrors the floor as well
            uint8_t* o = &out.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.w) + static_cast<std::size_t>(x)) * 4];
            for (int i = 0; i < 3; ++i) o[i] = static_cast<uint8_t>(std::clamp(rgb[i] * body + 255.0f * (shine + under), 0.0f, 255.0f));
            o[3] = static_cast<uint8_t>(std::lround(cover * 255.0f));
        }
    }
    return out;
}

} // namespace snooker::cues
