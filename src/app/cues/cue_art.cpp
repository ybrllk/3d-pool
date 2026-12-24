#include "app/cues/cue_art.hpp"

#include "app/cues/cue_canvas.hpp"
#include "app/cues/cue_dragon.hpp"
#include "app/cues/cue_gallery.hpp"
#include "app/cues/cue_shape.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <span>

namespace snooker::cues {

namespace {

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

// Of those painted here; the rest have painters of their own.
constexpr std::array<Look, 15> kLooks{{
    /* house      */ {hex(0x2a1a12), hex(0x131315), hex(0xffffff), 0.10f, kGold, hex(0x5a4520), hex(0x1a1a1d), true, false, hex(0x0c0705), 0.70f},
    /* bluestain  */ {hex(0x2c4f86), hex(0x1b2230), hex(0xffffff), 0.16f, kSilver, hex(0x55575e), hex(0x1a1a1d), true, false, hex(0x14284a), 0.60f},
    /* honey      */ {hex(0xc98a45), hex(0x33241a), hex(0xffd9a0), 0.16f, kSilver, hex(0x55575e), hex(0x1a1a1d), true, false, hex(0x7a4517), 0.55f},
    /* harbour    */ {hex(0x12347c), hex(0x101422), hex(0xffffff), 0.12f, kSilver, hex(0x55575e), hex(0x101422), true, false, hex(0x0a1c48), 0.55f},
    /* rosewood   */ {hex(0x701a12), hex(0x3a0c0c), hex(0xffc9a0), 0.14f, kGold, hex(0x5a4520), hex(0x220807), true, false, hex(0x2e0805), 0.70f},
    /* ember      */ {hex(0x6b1414), hex(0xf1ede2), hex(0x6e1414), 0.40f, hex(0xe8d9a8), hex(0x6b5a2c), hex(0x1a1a1d), true, false, hex(0x2c0606), 0.45f},
    /* jade       */ {hex(0x17171b), hex(0x0b3d2e), hex(0xf0ebd2), 0.24f, kGold, hex(0x5a4520)},
    /* glacier    */ {hex(0xe9eef6), hex(0xc7d0df), hex(0x1f4fd0), 0.25f, hex(0x1f4fd0), hex(0x112c78), hex(0x1f4fd0), false},
    /* carbon     */ {hex(0x17181a), {}, {}, 0.0f, {}, {}},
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

// Forged carbon: short pieces of black tape, pressed together every which way.
void forged(Canvas& c, float x0, float x1) {
    c.band(x0 - 5.0f, x1 + 5.0f, hex(0x141517), kLacquer);
    const int pieces = static_cast<int>((x1 - x0) * kRound / 22.0f);
    uint32_t seed = 0x5eed;
    const auto any = [&](float a, float b) { // Seeded: always the same cue
        seed = seed * 1664525u + 1013904223u;
        return a + (b - a) * static_cast<float>(seed >> 8) / 16777216.0f;
    };
    for (int i = 0; i < pieces; ++i) {
        const V2 at{any(x0 - 6.0f, x1 + 6.0f), any(0.0f, kRound)};
        const float turn = any(0.0f, kPi), half = any(4.5f, 10.0f), wide = any(1.8f, 4.2f), skew = any(-0.5f, 0.5f);
        const float cs = std::cos(turn), sn = std::sin(turn);
        const float light = any(0.0f, 1.0f); // How it catches the light
        const auto shade = static_cast<uint8_t>(8.0f + 74.0f * light * light * light);
        const float reach = half + wide;
        c.shape(at, {reach, reach}, [&](V2 q) {
            const float u = q.x * cs + q.y * sn, v = -q.x * sn + q.y * cs;
            return std::max(std::fabs(u + v * skew) - half, std::fabs(v) - wide);
        }, {shade, shade, static_cast<uint8_t>(shade + 2 + shade / 16)}, kLacquer);
    }
}

// The whole dragon cue, in millimetres from the end of the tip; `joint` is where the handle begins.
DragonCue dragonCue(Type type) {
    const auto mm = [](double m) { return static_cast<float>(m * 1000.0); };
    const float from = mm(parts(type).front().to), joint = mm(handleStart(type)) - from, end = mm(handleEnd(type)) - from;
    return {joint, end, std::clamp(0.42f * joint, 150.0f, 480.0f), type == Type::Snooker ? 165.0f : 145.0f};
}

Picture paint(int style, const Layout& l, int width) {
    const Look& k = kLooks[static_cast<std::size_t>(style)];
    Canvas c(l.length, width, width / 8);
    if (style == Carbon) { // Nothing but black, with a seam at the joint
        forged(c, 0.0f, l.length);
        c.band(-5.0f, l.joint, hex(0x0c0c0d), kLacquer);
        return std::move(c.pic);
    }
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
std::string_view idOf(int style) { return styles()[static_cast<std::size_t>(known(style))].id; }

// Those that cover the cue with one picture, on whatever part of it the canvas shows.
bool covered(int style) { return known(style) >= static_cast<int>(kLooks.size()); }
void paintCovered(Canvas& c, int style, Type type) {
    const DragonCue d = dragonCue(type);
    if (inGallery(idOf(style))) paintGallery(c, idOf(style), {d.joint, d.end, 1.0f});
    else paintDragon(c, d);
}

} // namespace

void cloud(Canvas& c, V2 at, float k, Rgb colour, uint8_t finish) {
    const float half = 0.5f * std::max(3.4f * k, 1.4f * c.pixel());
    c.shape(at, {48.0f * k, 26.0f * k}, [&](V2 q) {
        float d = 1e9f;
        for (const auto& s : cloudStrokes())
            for (std::size_t i = 1; i < s.size(); ++i) d = std::min(d, toSegment({q.x / k, q.y / k}, s[i - 1], s[i]));
        return d * k - half;
    }, colour, finish);
}

Picture paintHandle(int style, Type type, int width) {
    if (covered(style)) {
        const DragonCue d = dragonCue(type);
        Canvas c(d.end - d.joint, width, width / 8, d.joint);
        paintCovered(c, style, type);
        return std::move(c.pic);
    }
    return paint(known(style), type == Type::Snooker ? kSnookerHandle : type == Type::Jump ? kJumpHandle : kPool, width);
}

bool ownFront(int style) { return known(style) == Carbon || (covered(style) && (!inGallery(idOf(style)) || galleryFront(idOf(style)))); }

Picture paintFront(int style, Type type, int width) {
    const DragonCue d = dragonCue(type);
    Canvas c(d.joint, width, width / 8);
    if (covered(style)) paintCovered(c, style, type);
    else forged(c, 0.0f, d.joint);
    return std::move(c.pic);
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

Rgb mainColour(int style) {
    if (covered(style)) return inGallery(idOf(style)) ? galleryColour(idOf(style)) : hex(0x9a0f18);
    return kLooks[static_cast<std::size_t>(known(style))].base;
}

Rgb glowColour(int style) {
    if (covered(style)) return mainColour(style);
    if (style == Carbon) return hex(0x4f6a8c); // It has none: a steely one, for the black to stand out
    const Look& k = kLooks[static_cast<std::size_t>(known(style))];
    for (const Rgb& c : {k.base, k.wrap, k.ring})
        if (std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}) > 30) return c;
    return k.ring;
}

namespace {

// One pixel of a cue seen from the side, `off` from its middle line where it is `r` thick, `u` along its skin.
void lit(const Picture& skin, float u, float off, float r, uint8_t* o) {
    const float cover = std::clamp(r - std::fabs(off) + 0.5f, 0.0f, 1.0f);
    if (cover <= 0.0f) return;
    const float n = std::clamp(off / r, -0.999f, 0.999f);
    // Four samples of the skin: it runs together towards the edges
    const int x = static_cast<int>(u * static_cast<float>(skin.w) - 0.5f);
    float rgb[3]{}, finish = 0.0f;
    for (int k = 0; k < 4; ++k) {
        const float m = std::clamp((off + (static_cast<float>(k / 2) - 0.5f) * 0.5f) / r, -0.999f, 0.999f);
        const float turn = std::asin(m) / (2.0f * kPi) + kFront / kRound;
        const auto row = static_cast<std::size_t>(static_cast<int>(turn * static_cast<float>(skin.h)) % skin.h);
        const auto col = static_cast<std::size_t>(std::clamp(x + k % 2, 0, skin.w - 1));
        const uint8_t* s = &skin.rgba[(row * static_cast<std::size_t>(skin.w) + col) * 4];
        for (int i = 0; i < 3; ++i) rgb[i] += 0.25f * static_cast<float>(s[i]);
        finish += 0.25f * static_cast<float>(s[3]) / 255.0f;
    }
    const float body = 0.42f + 0.62f * std::sqrt(1.0f - n * n) - 0.24f * n; // Light from above
    const float shine = std::exp(-(n + 0.45f) * (n + 0.45f) * 42.0f) * (std::fabs(finish - 0.5f) < 0.25f ? 0.10f : finish > 0.75f ? 0.55f : 0.42f);
    const float under = finish > 0.75f ? 0.30f * std::exp(-(n - 0.55f) * (n - 0.55f) * 60.0f) : 0.0f; // Metal mirrors the floor as well
    for (int i = 0; i < 3; ++i) o[i] = static_cast<uint8_t>(std::clamp(rgb[i] * body + 255.0f * (shine + under), 0.0f, 255.0f));
    o[3] = static_cast<uint8_t>(std::lround(cover * 255.0f));
}

Picture clear(int w, int h) { return {w, h, std::vector<uint8_t>(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4)}; }

Picture plain(Rgb c, uint8_t finish = kLacquer) { return {1, 1, {c.r, c.g, c.b, finish}}; }

} // namespace

Picture sideView(int style, Type type, int width) {
    Picture skin;
    if (covered(style)) { // The whole dragon on the short handle
        Canvas c(kSmall.length, width * 2, width / 4);
        if (inGallery(idOf(style))) paintGallery(c, idOf(style), {0.0f, kSmall.length, 0.62f});
        else paintDragon(c, {0.0f, kSmall.length, 34.0f, 120.0f});
        skin = std::move(c.pic);
    } else {
        skin = paint(known(style), type == Type::Snooker ? kSmallSnooker : kSmall, width * 2);
    }
    Picture out = clear(width, width / 8);
    const float mid = 0.5f * static_cast<float>(out.h);
    for (int x = 0; x < out.w; ++x) {
        const float along = (static_cast<float>(x) + 0.5f) / static_cast<float>(out.w);
        const float r = mid * (0.74f + 0.24f * along); // It widens towards the end
        for (int y = 0; y < out.h; ++y)
            lit(skin, along, static_cast<float>(y) + 0.5f - mid, r, &out.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.w) + static_cast<std::size_t>(x)) * 4]);
    }
    return out;
}

Picture wholeCue(int style, Type type, int width) {
    constexpr double kThicker = 1.5; // Or it would be a line on a small picture
    const double whole = length(type), joint = handleStart(type), end = handleEnd(type), tipEnd = parts(type).front().to;
    double shaft = tipEnd;
    for (const Part& p : parts(type))
        if (p.what == Part::What::Ferrule) shaft = p.to;
    const auto wide = [&](double part) { return std::max(64, static_cast<int>(2.0 * width * part / whole)); };
    const bool front = ownFront(style), snooker = type == Type::Snooker;
    const Picture handle = paintHandle(style, type, wide(end - joint));
    const Picture wood = front ? paintFront(style, type, wide(joint - tipEnd)) : snooker ? paintAsh(wide(joint - shaft)) : plain({228, 199, 153});
    const Picture tip = plain(type == Type::Break ? Rgb{40, 40, 46} : Rgb{54, 104, 178}, kWrap), rubber = plain({9, 9, 9}, kWrap);
    const Picture ferrule = snooker ? plain({201, 162, 74}, kMetal) : plain({240, 236, 224});
    Picture out = clear(width, width / 32);
    const float mid = 0.5f * static_cast<float>(out.h);
    for (int x = 0; x < out.w; ++x) {
        const double at = (x + 0.5) / out.w * whole;
        const auto r = static_cast<float>(kThicker * radius(type, at) / whole * out.w);
        const Picture* skin = &handle;
        double from = joint, to = end;
        if (at < tipEnd) skin = &tip, from = 0.0, to = tipEnd;
        else if (at < joint && front) skin = &wood, from = tipEnd, to = joint;
        else if (at < shaft) skin = &ferrule, from = tipEnd, to = shaft;
        else if (at < joint) skin = &wood, from = shaft, to = joint;
        else if (at >= end) skin = &rubber, from = end, to = whole;
        for (int y = 0; y < out.h; ++y)
            lit(*skin, static_cast<float>((at - from) / (to - from)), static_cast<float>(y) + 0.5f - mid, r,
                &out.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(out.w) + static_cast<std::size_t>(x)) * 4]);
    }
    return out;
}

} // namespace snooker::cues
