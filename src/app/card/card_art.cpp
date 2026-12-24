#include "app/card/card_art.hpp"

#include "app/card/card_items.hpp"
#include "app/cues/cue_canvas.hpp"

#include <array>
#include <charconv>
#include <initializer_list>
#include <utility>

namespace snooker::card {

namespace {

using cues::blend;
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

Rgb along(std::initializer_list<Stop> stops, float t) {
    const Stop* last = stops.begin();
    for (const Stop& s : stops) {
        if (t <= s.at) return s.at > last->at ? blend(last->colour, s.colour, std::clamp((t - last->at) / (s.at - last->at), 0.0f, 1.0f)) : s.colour;
        last = &s;
    }
    return last->colour;
}

float roundBox(V2 p, V2 middle, V2 half, float round) { // Negative inside
    const float x = std::fabs(p.x - middle.x) - half.x + round, y = std::fabs(p.y - middle.y) - half.y + round;
    return std::hypot(std::max(x, 0.0f), std::max(y, 0.0f)) + std::min(std::max(x, y), 0.0f) - round;
}

float ellipse(V2 p, V2 middle, V2 half) { // Near enough at the rim, which is all that shows
    const float x = (p.x - middle.x) / half.x, y = (p.y - middle.y) / half.y;
    const float r = std::hypot(x, y);
    return (r - 1.0f) * std::min(half.x, half.y);
}

float hash(int n) { // The same picture every time
    const auto x = static_cast<uint32_t>(n) * 2654435761u;
    return static_cast<float>((x ^ (x >> 15)) % 10007u) / 10007.0f;
}

// A smooth line through a few points.
Shape curve(V2 a, V2 b, V2 c, V2 d, int steps = 24) {
    Shape out;
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps), u = 1.0f - t;
        const float w[4] = {u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t};
        out.push_back({w[0] * a.x + w[1] * b.x + w[2] * c.x + w[3] * d.x, w[0] * a.y + w[1] * b.y + w[2] * c.y + w[3] * d.y});
    }
    return out;
}

float toLine(V2 p, const Shape& line) {
    float d = 1e9f;
    for (std::size_t i = 1; i < line.size(); ++i) d = std::min(d, toSegment(p, line[i - 1], line[i]));
    return d;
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
        const int x0 = std::max(0, static_cast<int>(from.x / unit) - 1), x1 = std::min(pic.w, static_cast<int>(to.x / unit) + 2);
        const int y0 = std::max(0, static_cast<int>(from.y / unit) - 1), y1 = std::min(pic.h, static_cast<int>(to.y / unit) + 2);
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const V2 p = at(x, y);
                const float a = alpha * std::clamp(0.5f - distance(p) / unit, 0.0f, 1.0f);
                if (a > 0.0f) put(x, y, a, colour(p));
            }
    }
    template <class Distance> void shape(V2 from, V2 to, Distance distance, Rgb colour, float alpha = 1.0f) {
        shaded(from, to, distance, [colour](V2) { return colour; }, alpha);
    }
    void disc(V2 middle, float r, Rgb colour, float alpha = 1.0f) {
        shape({middle.x - r, middle.y - r}, {middle.x + r, middle.y + r}, [&](V2 p) { return std::hypot(p.x - middle.x, p.y - middle.y) - r; }, colour, alpha);
    }
    void box(V2 from, V2 to, Rgb colour, float alpha = 1.0f) {
        const V2 middle{0.5f * (from.x + to.x), 0.5f * (from.y + to.y)}, half{0.5f * (to.x - from.x), 0.5f * (to.y - from.y)};
        shape(from, to, [&](V2 p) { return roundBox(p, middle, half, 0.0f); }, colour, alpha);
    }
    void polygon(const Shape& s, Rgb colour, float alpha = 1.0f) {
        V2 lo = s.front(), hi = lo;
        for (const V2& v : s) lo = {std::min(lo.x, v.x), std::min(lo.y, v.y)}, hi = {std::max(hi.x, v.x), std::max(hi.y, v.y)};
        shape(lo, hi, [&](V2 p) { return toPolygon(p, s); }, colour, alpha);
    }
    void line(const Shape& s, float width, Rgb colour, float alpha = 1.0f) {
        V2 lo = s.front(), hi = lo;
        for (const V2& v : s) lo = {std::min(lo.x, v.x), std::min(lo.y, v.y)}, hi = {std::max(hi.x, v.x), std::max(hi.y, v.y)};
        const float half = 0.5f * width;
        shape({lo.x - half, lo.y - half}, {hi.x + half, hi.y + half}, [&](V2 p) { return toLine(p, s) - half; }, colour, alpha);
    }
    // Only what is inside stays.
    template <class Distance> void cut(Distance distance) {
        for (int y = 0; y < pic.h; ++y)
            for (int x = 0; x < pic.w; ++x) {
                uint8_t& a = pic.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(pic.w) + static_cast<std::size_t>(x)) * 4 + 3];
                a = static_cast<uint8_t>(std::lround(static_cast<float>(a) * std::clamp(0.5f - distance(at(x, y)) / unit, 0.0f, 1.0f)));
            }
    }

private:
    float unit;
    V2 at(int x, int y) const { return {(static_cast<float>(x) + 0.5f) * unit, (static_cast<float>(y) + 0.5f) * unit}; }
    void put(int x, int y, float a, Rgb c) { // Over what is there; a clear pixel takes the colour whole
        uint8_t* o = &pic.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(pic.w) + static_cast<std::size_t>(x)) * 4];
        const Rgb now = o[3] == 0 ? c : blend({o[0], o[1], o[2]}, c, a);
        o[0] = now.r, o[1] = now.g, o[2] = now.b;
        o[3] = static_cast<uint8_t>(std::lround(255.0f * a + static_cast<float>(o[3]) * (1.0f - a)));
    }
};

constexpr V2 kMiddle{0.5f * kWide, 0.5f * kHigh}, kCorner{kWide, kHigh};
constexpr Rgb kWhite{255, 255, 255}, kBlack{0, 0, 0};

// From one side to the other at `degrees`, as a sheet of metal catches the light.
float across(V2 p, float degrees) {
    const float a = degrees * kPi / 180.0f, dx = std::sin(a), dy = -std::cos(a);
    const float span = std::fabs(kWide * dx) + std::fabs(kHigh * dy);
    return ((p.x - kMiddle.x) * dx + (p.y - kMiddle.y) * dy) / span + 0.5f;
}

float glowFrom(V2 p, V2 at) { // 0 there, 1 in the farthest corner
    const float far = std::hypot(std::max(at.x, kWide - at.x), std::max(at.y, kHigh - at.y));
    return std::hypot(p.x - at.x, p.y - at.y) / far;
}
constexpr V2 kGlow{0.78f * kWide, 0.18f * kHigh};

// ------------------------------------------------------------------------------------------- balls
constexpr Rgb kIvory = hex(0xfbf7ee), kDot = hex(0xc81e2a);
Rgb ballColour(int number) { // 1 to 8, and the band of 9 to 15
    static constexpr Rgb kColours[8] = {hex(0xf3b81c), hex(0x1f4fd0), hex(0xc81e2a), hex(0x5b2a9b), hex(0xee7d18), hex(0x0f7a48), hex(0x7a1420), hex(0x17171b)};
    return kColours[(number - 1) % 8];
}

// ------------------------------------------------------------------------------------------- backgrounds
void lantern(Page& c, V2 top, float k, Rgb colour) {
    const auto at = [&](float x, float y) { return V2{top.x + k * x, top.y + k * y}; };
    const Rgb brass = hex(0xd7a93c);
    c.line({{top.x, 0.0f}, at(0, 60)}, 2.0f * k, hex(0x2a0d0d));
    const V2 middle = at(0, 88), half{34 * k, 27 * k};
    c.shaded({middle.x - half.x, middle.y - half.y}, {middle.x + half.x, middle.y + half.y}, [&](V2 p) { return ellipse(p, middle, half); },
             [&](V2 p) { return blend(blend(colour, kWhite, 0.32f), colour, std::clamp(std::hypot((p.x - middle.x) / half.x, (p.y - middle.y) / half.y), 0.0f, 1.0f)); });
    for (const float x : {-17.0f, 0.0f, 17.0f}) c.line(curve(at(x * 0.5f, 62), at(x * 1.35f, 74), at(x * 1.35f, 102), at(x * 0.5f, 114)), 1.6f * k, kBlack, 0.2f);
    c.box(at(-14, 57), at(14, 65), brass);
    c.box(at(-14, 111), at(14, 118), brass);
    c.line({at(0, 118), at(0, 144)}, 3.0f * k, brass);
}

void rackOfBalls(Page& c) {
    c.ground([](V2) { return hex(0x0d3f28); });
    int number = 1;
    for (int row = 0; row < 5; ++row)
        for (int i = 0; i <= row; ++i, ++number) {
            const V2 at{kWide - static_cast<float>(4 - row) * 78.0f - 70.0f, 0.5f * kHigh + (static_cast<float>(i) - 0.5f * static_cast<float>(row)) * 90.0f};
            c.disc(at, 44.0f, ballColour(number));
            c.disc({at.x - 13.0f, at.y - 15.0f}, 10.0f, kWhite, 0.28f);
        }
    c.shape({}, kCorner, [](V2) { return -9.0f; }, hex(0x06281a), 0.42f);
}

void chalkDust(Page& c) {
    c.ground([](V2 p) { return along({{0.0f, hex(0x24609f)}, {1.0f, hex(0x163c70)}}, glowFrom(p, kGlow)); });
    const Rgb dust = hex(0x9ed0ff);
    c.line(curve({-20, 320}, {120, 170}, {330, 380}, {600, 80}), 62.0f, hex(0xbfe2ff), 0.11f);
    c.line(curve({-20, 300}, {140, 190}, {330, 340}, {600, 60}), 30.0f, hex(0xbfe2ff), 0.10f);
    for (int i = 0; i < 90; ++i) c.disc({hash(i * 3 + 1) * kWide, hash(i * 3 + 2) * kHigh}, 1.5f + 13.0f * hash(i * 3 + 3) * hash(i + 400), dust, 0.06f + 0.14f * hash(i + 700));
}

void spotlight(Page& c) {
    c.ground([](V2 p) { return along({{0.0f, hex(0x7a3cc4)}, {0.6f, hex(0x34125f)}, {1.0f, hex(0x170530)}}, glowFrom(p, kGlow)); });
    for (int i = 0; i < 9; ++i) {
        const float x = -80.0f + 95.0f * static_cast<float>(i);
        c.polygon({{440, 60}, {x, 420}, {x + 40, 420}}, kWhite, 0.05f);
    }
}

void firstLight(Page& c) {
    c.ground([](V2 p) { return along({{0.0f, hex(0x1b2a5c)}, {0.62f, hex(0xa84c5c)}, {0.80f, hex(0xe0884e)}, {1.0f, hex(0xffc46b)}}, p.y / kHigh); });
    c.disc({150, 262}, 74.0f, hex(0xffe6a6), 0.16f);
    c.disc({150, 262}, 52.0f, hex(0xffe6a6));
    c.polygon({{-5, 360}, {-5, 270}, {80, 270}, {80, 236}, {126, 236}, {126, 270}, {186, 270}, {186, 216}, {216, 216}, {216, 170}, {238, 170}, {238, 216}, {308, 216},
               {308, 250}, {388, 250}, {388, 232}, {448, 232}, {448, 254}, {565, 254}, {565, 360}}, hex(0x141a38));
    const Shape smoke = curve({227, 164}, {206, 120}, {250, 104}, {228, 62});
    c.line(smoke, 13.0f, kWhite, 0.10f);
    c.line(smoke, 7.0f, kWhite, 0.16f);
    for (const V2& w : {V2{92, 254}, V2{203, 240}, V2{257, 236}, V2{406, 250}, V2{478, 268}}) c.box({w.x - 6, w.y - 7}, {w.x + 6, w.y + 7}, hex(0xffd166));
}

void lanternStreet(Page& c) {
    c.ground([](V2 p) { return along({{0.0f, hex(0x2a0a1e)}, {0.6f, hex(0x7a1626)}, {1.0f, hex(0xd8541f)}}, p.y / kHigh); });
    const Rgb red = hex(0xe8262f), orange = hex(0xff8a2a);
    lantern(c, {52, 52}, 0.62f, orange);
    lantern(c, {376, -26}, 0.92f, orange);
    lantern(c, {300, 4}, 1.0f, red);
    c.polygon({{-5, 360}, {-5, 232}, {60, 202}, {124, 232}, {124, 190}, {204, 152}, {286, 190}, {286, 226}, {356, 194}, {428, 226}, {428, 168}, {498, 138}, {565, 166}, {565, 360}}, hex(0x1c0714), 0.86f);
    lantern(c, {238, 176}, 0.5f, red);
    lantern(c, {470, 150}, 0.42f, orange);
}

void cityAtNight(Page& c) {
    c.ground([](V2 p) { return along({{0.0f, hex(0x0b0a2a)}, {0.55f, hex(0x3a1766)}, {1.0f, hex(0xc02a7a)}}, p.y / kHigh); });
    c.disc({356, 72}, 54.0f, hex(0xffd9ec), 0.12f);
    c.disc({356, 72}, 34.0f, hex(0xffd9ec));
    for (int i = 0; i < 17; ++i) {
        const float x = 34.0f * static_cast<float>(i), top = kHigh - 80.0f - static_cast<float>((i * 53) % 150);
        c.box({x, top}, {x + 31.0f, kHigh + 5.0f}, hex(0x0a0820));
        for (int j = 0; j < 7; ++j) { // None down where the name and the figures are
            const float y = top + 12.0f + 13.0f * static_cast<float>(j);
            if ((i * j + j) % 3 == 0 && y < 262.0f) c.box({x + 5.0f + 13.0f * static_cast<float>(j % 2), y}, {x + 12.0f + 13.0f * static_cast<float>(j % 2), y + 6.0f}, j % 2 ? hex(0xffd166) : hex(0x54e0ff), 0.85f);
        }
    }
}

// One lamp over a table, and nobody there.
void quietRoom(Page& c) {
    c.ground([](V2 p) { return along({{0.0f, hex(0x1d3a42)}, {0.55f, hex(0x122329)}, {1.0f, hex(0x0a1418)}}, glowFrom(p, {390.0f, 90.0f})); });
    c.polygon({{372, 74}, {428, 74}, {520, 262}, {280, 262}}, hex(0xffe2a0), 0.10f);
    c.polygon({{382, 74}, {418, 74}, {474, 262}, {326, 262}}, hex(0xffe2a0), 0.10f);
    c.box({398, -5}, {402, 52}, hex(0x05090b));
    c.polygon({{386, 50}, {414, 50}, {436, 76}, {364, 76}}, hex(0x2f7a5c));
    c.box({364, 74}, {436, 78}, hex(0xffe2a0));
    c.box({286, 254}, {514, 262}, hex(0x2f7a5c));
    c.box({276, 262}, {524, 276}, hex(0x3b2417));
    c.box({292, 276}, {304, 330}, hex(0x2a1910));
    c.box({496, 276}, {508, 330}, hex(0x2a1910));
    c.disc({372, 248}, 7.0f, kIvory);
    c.box({-5, 330}, {565, 365}, hex(0x081013));
}

void background(Page& c, std::string_view id) {
    if (id == "quietroom") return quietRoom(c);
    if (id == "rack") return rackOfBalls(c);
    if (id == "chalkdust") return chalkDust(c);
    if (id == "spotlight") return spotlight(c);
    if (id == "firstlight") return firstLight(c);
    if (id == "lanterns") return lanternStreet(c);
    if (id == "city") return cityAtNight(c);
    if (id == "green") return c.ground([](V2 p) { return along({{0.0f, hex(0x178a50)}, {0.65f, hex(0x0c5a34)}, {1.0f, hex(0x063a21)}}, glowFrom(p, {kMiddle.x, 0.0f})); });
    if (id == "night") return c.ground([](V2 p) { return along({{0.0f, hex(0x2a5ee0)}, {0.65f, hex(0x10236a)}, {1.0f, hex(0x0a1232)}}, glowFrom(p, kGlow)); });
    c.ground([](V2 p) { return along({{0.0f, hex(0xb3262f)}, {0.7f, hex(0x4a0d18)}, {1.0f, hex(0x23070e)}}, glowFrom(p, kGlow)); });
}

// ------------------------------------------------------------------------------------------- frames
Rgb rimColour(std::string_view id, V2 p) {
    if (id == "walnut") {
        const float grain = p.x + 2.5f * std::sin(p.y * 0.031f) + 1.2f * std::sin(p.y * 0.11f + p.x * 0.05f);
        const float t = std::fmod(grain + 40.0f, 19.0f);
        return along({{0.0f, hex(0x5b3318)}, {4.5f, hex(0x643a1e)}, {7.0f, hex(0x7a4a28)}, {9.0f, hex(0x6d4023)}, {10.5f, hex(0x3f220f)}, {12.5f, hex(0x643a1e)}, {19.0f, hex(0x5b3318)}}, t);
    }
    if (id == "rail") return along({{0.0f, hex(0x3a281e)}, {1.0f, hex(0x120c09)}}, p.y / kHigh);
    if (id == "silver") return along({{0.0f, hex(0xf2f5fb)}, {0.35f, hex(0x8d9ab0)}, {0.52f, hex(0xffffff)}, {0.72f, hex(0x7c8aa2)}, {1.0f, hex(0xdfe6f1)}}, across(p, 135.0f));
    if (id == "gold") return along({{0.0f, hex(0xffe39a)}, {0.35f, hex(0xc98a1c)}, {0.50f, hex(0xfff0b8)}, {0.70f, hex(0xb87812)}, {1.0f, hex(0xffd97a)}}, across(p, 135.0f));
    if (id == "brass") return along({{0.0f, hex(0x7b5a1e)}, {0.45f, hex(0xd7b25a)}, {1.0f, hex(0x6b4a14)}}, across(p, 160.0f));
    if (id == "porcelain") return hex(0xf3f6fb);
    if (id == "mended") return along({{0.0f, hex(0x4a525e)}, {0.5f, hex(0x2b313a)}, {1.0f, hex(0x3d4550)}}, across(p, 135.0f));
    if (id == "neon") return hex(0x0b0a18);
    return along({{0.0f, hex(0xe4e6ee)}, {1.0f, hex(0xb9bdcb)}}, across(p, 135.0f));
}

float outside(V2 p) { return roundBox(p, kMiddle, kMiddle, kOuterRound); }
float inside(V2 p, float grow = 0.0f) { return roundBox(p, kMiddle, {kMiddle.x - kRim + grow, kMiddle.y - kRim + grow}, kInnerRound + grow); }

void frame(Page& c, std::string_view id) {
    c.shaded({}, kCorner, [](V2 p) { return -inside(p); }, [&](V2 p) { return rimColour(id, p); });
    const auto edge = [&](float width, Rgb colour, float at = 0.0f) { // A line round the inside
        c.shape({}, kCorner, [&](V2 p) { return std::fabs(inside(p, at)) - 0.5f * width; }, colour);
    };
    if (id == "brass") edge(2.5f, hex(0x3a270a), 1.2f);
    if (id == "mended") { // Broken in many places, and put together with gold
        const Rgb gold = hex(0xf0c35a);
        for (int i = 0; i < 26; ++i) {
            const float t = (static_cast<float>(i) + 0.2f + 0.6f * hash(i * 5 + 1)) / 26.0f * (2.0f * (kWide + kHigh)), lean = 16.0f * (hash(i * 5 + 2) - 0.5f);
            const bool top = t < kWide, right = !top && t < kWide + kHigh, bottom = !top && !right && t < 2.0f * kWide + kHigh;
            const float at = top ? t : right ? t - kWide : bottom ? t - kWide - kHigh : t - 2.0f * kWide - kHigh;
            const auto place = [&](float along, float in) {
                return top ? V2{along, in} : bottom ? V2{along, kHigh - in} : right ? V2{kWide - in, along} : V2{in, along};
            };
            c.line({place(at, -2), place(at + 0.6f * lean, 0.35f * kRim), place(at - 0.3f * lean, 0.65f * kRim), place(at + lean, kRim + 2)}, 1.8f + 1.4f * hash(i * 5 + 3), gold);
        }
        edge(1.6f, gold, 0.8f);
    }
    if (id == "rail") {
        const auto sight = [&](float x, float y) { c.polygon({{x, y - 3.6f}, {x + 3.6f, y}, {x, y + 3.6f}, {x - 3.6f, y}}, hex(0xf3ead0)); };
        for (int i = 1; i <= 7; ++i)
            for (const float y : {0.5f * kRim, kHigh - 0.5f * kRim}) sight(70.0f * static_cast<float>(i), y);
        for (const float x : {0.5f * kRim, kWide - 0.5f * kRim})
            for (const float y : {88.0f, 176.5f, 265.0f}) sight(x, y);
    }
    if (id == "porcelain") {
        const Rgb blue = hex(0x1a3f9c);
        edge(2.2f, blue, 1.0f);
        for (int i = 0; i < 12; ++i)
            for (const float y : {5.3f, kHigh - 4.4f}) { // Small clouds
                const float x = 43.5f + 43.0f * static_cast<float>(i);
                Shape s = curve({x - 8, y + 2}, {x - 13, y + 1}, {x - 9, y - 3}, {x - 5, y - 2}, 8);
                for (const V2& v : curve({x - 5, y - 2}, {x - 3, y - 6}, {x + 3, y - 5}, {x + 3, y - 2}, 8)) s.push_back(v);
                for (const V2& v : curve({x + 3, y - 2}, {x + 8, y - 4}, {x + 12, y + 1}, {x + 8, y + 2}, 8)) s.push_back(v);
                s.push_back({x - 8, y + 2});
                c.line(s, 1.2f, blue);
            }
    }
    if (id == "neon") {
        constexpr std::array<std::pair<float, float>, 3> kTubes{{{8.0f, 0.10f}, {5.0f, 0.22f}, {2.8f, 1.0f}}}; // Width, strength
        const auto tube = [&](auto distance, Rgb colour) {
            for (const auto& [width, alpha] : kTubes)
                c.shape({}, kCorner, [&, w = width](V2 p) { return std::fabs(distance(p)) - 0.5f * w; }, colour, alpha);
            c.shape({}, kCorner, [&](V2 p) { return std::fabs(distance(p)) - 0.45f; }, blend(colour, kWhite, 0.7f));
        };
        tube([](V2 p) { return outside(p) + 2.8f; }, hex(0xff3fa4));
        tube([](V2 p) { return inside(p) - 1.2f; }, hex(0x19c8ff));
    }
}

std::string_view idOf(Part part, int item) {
    Look look{};
    look[static_cast<std::size_t>(part)] = item;
    return itemsOf(part)[static_cast<std::size_t>(known(look)[static_cast<std::size_t>(part)])].id;
}

} // namespace

Picture paintFace(int frameItem, int backgroundItem, int width) {
    Page c(width, heightFor(width), kWide);
    background(c, idOf(Part::Background, backgroundItem));
    frame(c, idOf(Part::Frame, frameItem));
    c.cut(outside);
    return std::move(c.pic);
}

Picture paintFrame(int item, int width) {
    Page c(width, heightFor(width), kWide);
    frame(c, idOf(Part::Frame, item));
    c.cut(outside);
    return std::move(c.pic);
}

Picture paintBackground(int item, int width) {
    Page c(width, heightFor(width), kWide);
    background(c, idOf(Part::Background, item));
    return std::move(c.pic);
}

int ballNumber(int ball) {
    const std::string_view id = idOf(Part::Ball, ball);
    int n = 0;
    std::from_chars(id.data(), id.data() + id.size(), n);
    return id == "gold8" ? 8 : n;
}

Picture paintBall(int ball, int size) {
    const std::string_view id = idOf(Part::Ball, ball);
    const int number = ballNumber(ball);
    Page c(size, size, 100.0f);
    const auto plain = [&](Rgb colour) { c.ground([colour](V2) { return colour; }); };
    if (id == "dots") {
        plain(hex(0xf7f1e2));
        for (const auto& [x, y, r] : {std::array{50.0f, 50.0f, 8.0f}, {17.0f, 44.0f, 5.5f}, {83.0f, 42.0f, 5.5f}, {45.0f, 13.0f, 5.0f}, {55.0f, 87.0f, 5.0f}}) c.disc({x, y}, r, kDot);
    } else if (id == "marble") {
        plain(hex(0x173f36));
        const Rgb vein = hex(0x9fe0c8);
        for (const Shape& s : {curve({-10, 30}, {30, 6}, {60, 56}, {110, 28}), curve({-10, 62}, {24, 46}, {44, 88}, {110, 64}), curve({12, -5}, {34, 30}, {14, 70}, {30, 110}),
                               curve({72, -5}, {56, 40}, {90, 70}, {80, 110})})
            c.line(s, 5.0f, vein, 0.22f), c.line(s, 2.0f, vein, 0.75f);
        c.line(curve({-10, 44}, {40, 30}, {60, 66}, {110, 48}), 1.5f, kWhite, 0.8f);
    } else if (id == "porcelain") {
        plain(hex(0xf4f6fa));
        const Rgb blue = hex(0x1a3f9c);
        Shape cloud = curve({24, 58}, {10, 56}, {14, 40}, {28, 43}, 12);
        for (const Shape& s : {curve({28, 43}, {31, 26}, {53, 26}, {55, 42}, 12), curve({55, 42}, {68, 36}, {80, 52}, {68, 58}, 12)}) cloud.insert(cloud.end(), s.begin(), s.end());
        cloud.push_back({24, 58});
        c.line(cloud, 3.4f, blue);
        c.line(curve({32, 78}, {46, 86}, {66, 84}, {78, 74}), 3.0f, blue);
        c.line(curve({56, 20}, {68, 20}, {78, 26}, {83, 35}), 3.0f, blue);
    } else if (id == "moon") {
        plain(hex(0xd9d6cc));
        for (const auto& [x, y, r] : {std::array{34.0f, 36.0f, 13.0f}, {66.0f, 60.0f, 17.0f}, {36.0f, 74.0f, 8.0f}, {70.0f, 26.0f, 7.0f}, {17.0f, 58.0f, 5.0f}, {52.0f, 88.0f, 5.0f}}) {
            c.disc({x, y}, r, hex(0xa9a79f));
            c.disc({x + 0.12f * r, y + 0.14f * r}, 0.84f * r, hex(0xb7b5ac));
        }
    } else if (id == "twosides") {
        plain(hex(0x1f7ae0));
        c.polygon({{100, -10}, {120, 110}, {4, 110}}, hex(0xffb52e));
        c.polygon({{96, -10}, {104, -10}, {8, 110}, {0, 110}}, kIvory);
    } else if (id == "blank") {
        plain(hex(0x8f939f));
    } else if (id == "black") {
        plain(hex(0x111113));
    } else if (id == "gold8") {
        plain(hex(0xd9a22a));
        c.polygon({{-10, 92}, {92, -10}, {114, -10}, {-10, 114}}, kWhite, 0.25f);
    } else if (number > 8) {
        plain(kIvory);
        c.box({-5, 26}, {105, 74}, ballColour(number));
    } else {
        plain(ballColour(number));
    }
    if (number > 0 || id == "blank" || id == "twosides") c.disc({50, 50}, 21.0f, kIvory);
    // Lit from the upper left
    const V2 light{34, 26};
    const auto far = [&](V2 p) { return std::hypot(p.x - light.x, p.y - light.y) / 85.0f; };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const float k = 100.0f / static_cast<float>(size), t = far({(static_cast<float>(x) + 0.5f) * k, (static_cast<float>(y) + 0.5f) * k});
            const float white = t < 0.25f ? 0.70f - 2.32f * t : t < 0.6f ? 0.12f * (0.6f - t) / 0.35f : 0.0f, dark = std::clamp((t - 0.6f) / 0.4f, 0.0f, 1.0f) * 0.5f;
            uint8_t* o = &c.pic.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(size) + static_cast<std::size_t>(x)) * 4];
            const Rgb lit = blend(blend({o[0], o[1], o[2]}, kWhite, white), kBlack, dark);
            o[0] = lit.r, o[1] = lit.g, o[2] = lit.b;
        }
    c.cut([](V2 p) { return std::hypot(p.x - 50.0f, p.y - 50.0f) - 49.0f; });
    return std::move(c.pic);
}

Rgb frameColour(int item) { return rimColour(idOf(Part::Frame, item), {0.3f * kWide, 0.3f * kHigh}); }

} // namespace snooker::card
