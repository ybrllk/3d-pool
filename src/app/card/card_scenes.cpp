#include "app/card/card_scenes.hpp"

#include "app/card/card_art.hpp"
#include "app/card/rank_art.hpp"

#include <array>

namespace snooker::card {

namespace {

using namespace paint;

constexpr Rgb kWhite{255, 255, 255}, kBlack{0, 0, 0};
constexpr V2 kAll{kWide, kHigh};

float corner(int x, int y) { return hash(x * 7919 + y * 104729 + 17); }

float cloud(V2 p, int octaves) { // 0 to 1, soft
    float sum = 0.0f, weight = 0.5f, total = 0.0f;
    for (int o = 0; o < octaves; ++o) {
        const float fx = std::floor(p.x), fy = std::floor(p.y), x = p.x - fx, y = p.y - fy;
        const int ix = static_cast<int>(fx) + 1000 + 57 * o, iy = static_cast<int>(fy) + 1000;
        const float u = x * x * (3.0f - 2.0f * x), v = y * y * (3.0f - 2.0f * y);
        const float top = corner(ix, iy) + (corner(ix + 1, iy) - corner(ix, iy)) * u, low = corner(ix, iy + 1) + (corner(ix + 1, iy + 1) - corner(ix, iy + 1)) * u;
        sum += weight * (top + (low - top) * v);
        total += weight;
        weight *= 0.5f;
        p = {p.x * 2.03f + 3.1f, p.y * 2.03f + 1.7f};
    }
    return sum / total;
}

float smooth(float lo, float hi, float v) {
    const float t = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float off(V2 a, V2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

void glow(Page& c, V2 at, float r, Rgb colour, float strength) { // Fades to nothing at r
    constexpr int kSteps = 14;
    for (int i = kSteps; i >= 1; --i) c.disc(at, r * static_cast<float>(i) / kSteps, colour, strength / kSteps);
}

// ------------------------------------------------------------------------------------------- landscapes
// Hills in ink, one behind the other with mist between, under a red sun.
void inkMountains(Page& c) {
    c.ground([](V2 p) { return along({{0.0f, hex(0x16303c)}, {0.45f, hex(0x3c6470)}, {0.72f, hex(0x5d838a)}, {1.0f, hex(0x22424c)}}, p.y / kHigh + 0.10f * (cloud({p.x * 0.012f, p.y * 0.03f}, 4) - 0.5f)); });
    const V2 sun{396, 104};
    glow(c, sun, 120.0f, hex(0xff7a4a), 0.55f);
    c.disc(sun, 46.0f, hex(0xd8402c));
    c.disc({sun.x - 8.0f, sun.y - 10.0f}, 34.0f, hex(0xf0683e), 0.55f);
    constexpr std::array<std::array<float, 5>, 5> kRidges{{// Height, swing, how fine, shift, darkness
        {176.0f, 78.0f, 0.0085f, 3.0f, 0.25f}, {206.0f, 86.0f, 0.0105f, 11.0f, 0.45f}, {236.0f, 72.0f, 0.0130f, 23.0f, 0.64f}, {266.0f, 56.0f, 0.0150f, 37.0f, 0.82f}, {304.0f, 40.0f, 0.0190f, 52.0f, 1.0f}}};
    for (const auto& [level, swing, fine, shift, dark] : kRidges) {
        const auto top = [&, y0 = level, s = swing, f = fine, at = shift](float x) {
            const float n = cloud({x * f + at, at}, 5), peak = 1.0f - std::fabs(2.0f * n - 1.0f);
            return y0 + 0.42f * s - 1.5f * s * peak * peak;
        };
        c.shaded({}, kAll, [&](V2 p) { return 0.72f * (top(p.x) - p.y); }, [&, d = dark](V2 p) {
            const float below = p.y - top(p.x), ink = 1.0f - smooth(0.0f, 95.0f, below), stroke = cloud({p.x * 0.055f + 0.02f * p.y, p.y * 0.030f + 40.0f}, 5);
            const Rgb body = blend(hex(0x4e737c), hex(0x0a1a22), d);
            const Rgb mist = blend(hex(0x80a4a8), hex(0x173039), d);
            return blend(mist, blend(body, blend(body, kWhite, 0.16f), 0.55f * smooth(0.46f, 0.74f, stroke)), 0.25f + 0.75f * ink);
        });
    }
    for (int i = 0; i < 5; ++i) { // Cranes
        const V2 at{300.0f - 24.0f * static_cast<float>(i) + 6.0f * hash(i + 9), 92.0f + 13.0f * static_cast<float>(i % 3) + 10.0f * hash(i + 3)};
        const float k = 8.5f - 0.9f * static_cast<float>(i);
        c.line(curve({at.x - k * 1.3f, at.y - k * 0.5f}, {at.x - k * 0.6f, at.y - k * 0.7f}, {at.x - k * 0.2f, at.y - k * 0.2f}, at, 8), 1.7f, kWhite, 0.92f);
        c.line(curve(at, {at.x + k * 0.3f, at.y - k * 0.5f}, {at.x + k * 0.8f, at.y - k * 0.8f}, {at.x + k * 1.4f, at.y - k * 0.3f}, 8), 1.7f, kWhite, 0.92f);
    }
    for (const auto& [x, y, k] : {std::array{486.0f, 262.0f, 1.0f}, {512.0f, 268.0f, 0.8f}, {462.0f, 270.0f, 0.62f}}) { // Pines
        c.line({{x, y + 26 * k}, {x + 2 * k, y - 22 * k}}, 2.6f * k, hex(0x061017));
        for (int t = 0; t < 4; ++t) {
            const float w = (22.0f - 4.0f * static_cast<float>(t)) * k, ty = y + (10.0f - 11.0f * static_cast<float>(t)) * k;
            c.shape({x - w, ty - 6 * k}, {x + w, ty + 6 * k}, [&, tx = x + (t % 2 == 0 ? 3.0f : -3.0f) * k, h = 4.2f * k](V2 p) { return ellipse(p, {tx, ty}, {w, h}); }, hex(0x081820));
        }
    }
}

void lotus(Page& c, V2 at, float r, float cut) {
    c.shape({at.x - r, at.y - r}, {at.x + r, at.y + r}, [&](V2 p) { return off(p, {at.x + 3.0f, at.y + 5.0f}) - r; }, kBlack, 0.30f);
    const auto leaf = [&](V2 p) {
        const float a = std::atan2(p.y - at.y, p.x - at.x) - cut, turned = std::fabs(std::remainder(a, 2.0f * kPi));
        return std::max(off(p, at) - r, (0.22f - turned) * off(p, at));
    };
    c.shaded({at.x - r, at.y - r}, {at.x + r, at.y + r}, leaf, [&](V2 p) {
        const float a = std::atan2(p.y - at.y, p.x - at.x), vein = std::fabs(std::sin(a * 6.0f));
        return blend(blend(hex(0x2f8f60), hex(0x0c4a38), off(p, at) / r), hex(0x7fd0a0), vein < 0.10f ? 0.55f : 0.0f);
    });
}

void koi(Page& c, const Shape& spine, float wide, Rgb body, Rgb patch, int seed) {
    const auto n = spine.size();
    const auto side = [&](std::size_t i, float w) {
        const V2 a = spine[i > 0 ? i - 1 : 0], b = spine[std::min(i + 1, n - 1)];
        const float l = std::max(0.001f, off(a, b));
        return V2{spine[i].x - (b.y - a.y) / l * w, spine[i].y + (b.x - a.x) / l * w};
    };
    const auto width = [&](std::size_t i) { // Head first
        const float t = static_cast<float>(i) / static_cast<float>(n - 1);
        return wide * std::pow(std::max(0.0f, std::sin(kPi * std::min(1.0f, 0.004f + 0.996f * std::pow(t, 0.72f)))), 0.55f) * (1.0f - 0.60f * t);
    };
    const auto fin = [&](std::size_t i, float out, float back, float sign) {
        const V2 root = side(i, sign * 0.7f * width(i)), tip = side(std::min(n - 1, i + static_cast<std::size_t>(back)), sign * out);
        const V2 end = side(std::min(n - 1, i + static_cast<std::size_t>(0.6f * back)), sign * 0.6f * width(i));
        Shape s = curve(root, side(i, sign * out * 0.8f), tip, tip, 10);
        s.push_back(end);
        c.polygon(s, blend(body, kWhite, 0.35f), 0.62f);
    };
    Shape shade; // On the bottom of the pond
    Shape outline;
    for (std::size_t i = 0; i < n; ++i) outline.push_back(side(i, width(i)));
    for (std::size_t i = n; i-- > 0;) outline.push_back(side(i, -width(i)));
    for (const V2& v : outline) shade.push_back({v.x + 9.0f, v.y + 14.0f});
    c.polygon(shade, kBlack, 0.28f);
    const V2 tail = spine.back(), before = spine[n - 4];
    const float l = std::max(0.001f, off(tail, before)), dx = (tail.x - before.x) / l, dy = (tail.y - before.y) / l;
    for (const float lean : {-0.55f, 0.55f}) { // The tail, like silk
        const V2 to{tail.x + wide * 2.5f * (dx * std::cos(lean) - dy * std::sin(lean)), tail.y + wide * 2.5f * (dx * std::sin(lean) + dy * std::cos(lean))};
        Shape s = curve({tail.x - dx * 4.0f, tail.y - dy * 4.0f}, {tail.x + dx * wide, tail.y + dy * wide}, to, to, 12);
        s.push_back({tail.x + dx * wide * 1.25f, tail.y + dy * wide * 1.25f});
        c.polygon(s, blend(body, kWhite, 0.25f), 0.72f);
    }
    for (const float sign : {-1.0f, 1.0f}) fin(n / 5, wide * 2.1f, 5.0f, sign), fin(n / 2, wide * 1.35f, 4.0f, sign);
    c.shaded({}, kAll, [&](V2 p) { return toPolygon(p, outline); }, [&](V2 p) {
        const float mark = cloud({p.x * 0.050f + static_cast<float>(seed), p.y * 0.050f}, 3), across = std::clamp(toLine(p, spine) / wide, 0.0f, 1.0f);
        const float scale = std::fabs(std::sin(p.x * 0.95f) * std::sin(p.y * 0.95f));
        const Rgb base = blend(blend(body, kWhite, 0.25f), blend(body, kBlack, 0.35f), across * across);
        return blend(blend(base, blend(patch, kBlack, 0.35f * across), smooth(0.50f, 0.54f, mark)), kWhite, scale > 0.86f ? 0.22f : 0.0f);
    });
    for (const float sign : {-1.0f, 1.0f}) c.disc(side(2, sign * 0.62f * width(2)), 1.7f, hex(0x101014));
}

void koiPond(Page& c) {
    c.ground([](V2 p) {
        const float n = cloud({p.x * 0.010f, p.y * 0.016f}, 5), web = std::fabs(cloud({p.x * 0.028f + 9.0f, p.y * 0.036f}, 3) - 0.5f);
        const Rgb deep = along({{0.0f, hex(0x0c5560)}, {0.55f, hex(0x083a48)}, {1.0f, hex(0x041f2c)}}, 0.62f * off(p, {400.0f, 150.0f}) / 300.0f + 0.4f * (n - 0.3f));
        return blend(deep, hex(0x7ff0e0), 0.16f * (1.0f - smooth(0.0f, 0.035f, web)) * smooth(330.0f, 90.0f, off(p, {410.0f, 150.0f}))); // Light on the bottom
    });
    koi(c, curve({462, 118}, {408, 58}, {318, 92}, {296, 176}, 26), 17.0f, hex(0xfff2e2), hex(0xe8401c), 5);
    koi(c, curve({330, 236}, {392, 268}, {478, 236}, {492, 152}, 26), 15.0f, hex(0xf6a21c), hex(0xfff0d0), 31);
    for (const auto& [x, y, r] : {std::array{438.0f, 182.0f, 30.0f}, {438.0f, 182.0f, 44.0f}, {250.0f, 214.0f, 18.0f}, {250.0f, 214.0f, 28.0f}})
        c.shape({x - r - 2, y - r - 2}, {x + r + 2, y + r + 2}, [&, m = V2{x, y}, q = r](V2 p) { return std::fabs(ellipse(p, m, {q, 0.62f * q})) - 0.7f; }, hex(0xc8fff4), 0.32f);
    lotus(c, {534, 64}, 40.0f, 2.4f);
    lotus(c, {500, 22}, 26.0f, 1.2f);
    lotus(c, {24, 196}, 36.0f, -0.4f);
    lotus(c, {58, 232}, 22.0f, -2.2f);
    for (int i = 0; i < 9; ++i) { // One flower
        const float a = 2.0f * kPi * static_cast<float>(i) / 9.0f;
        const V2 tip{519.0f + 19.0f * std::cos(a), 44.0f + 15.0f * std::sin(a)};
        c.polygon({{519, 44}, {519 + 11.0f * std::cos(a - 0.36f), 44 + 9.0f * std::sin(a - 0.36f)}, tip, {519 + 11.0f * std::cos(a + 0.36f), 44 + 9.0f * std::sin(a + 0.36f)}}, blend(hex(0xffc7dc), hex(0xff7fae), 0.35f * hash(i)), 0.96f);
    }
    c.disc({519, 44}, 4.6f, hex(0xffd24a));
}

void fallingStars(Page& c) {
    c.ground([](V2 p) {
        const float band = std::fabs((p.y - 40.0f) - 0.52f * (p.x - 60.0f)) / 130.0f + 0.9f * (cloud({p.x * 0.010f, p.y * 0.014f}, 5) - 0.5f);
        const float n = cloud({p.x * 0.017f + 30.0f, p.y * 0.021f}, 5), way = 1.0f - smooth(0.0f, 0.95f, band);
        Rgb sky = along({{0.0f, hex(0x0a0a2c)}, {0.6f, hex(0x1a1450)}, {1.0f, hex(0x3a1c62)}}, p.y / kHigh);
        sky = blend(sky, blend(hex(0x5a3cc8), hex(0xe0559c), smooth(0.38f, 0.68f, n)), 0.72f * way * smooth(0.28f, 0.72f, n));
        return blend(sky, hex(0xffd8f0), 0.28f * way * way * smooth(0.55f, 0.8f, n));
    });
    for (int i = 0; i < 240; ++i) {
        const V2 at{hash(i * 5 + 1) * kWide, hash(i * 5 + 2) * kHigh};
        const float k = hash(i * 5 + 3);
        c.disc(at, 0.45f + 1.0f * k * k * k, i % 5 == 0 ? hex(0xffe2b0) : i % 7 == 0 ? hex(0xa8d8ff) : kWhite, 0.45f + 0.55f * k);
    }
    for (const auto& [x, y, l] : {std::array{430.0f, 82.0f, 128.0f}, {506.0f, 168.0f, 78.0f}, {330.0f, 214.0f, 58.0f}}) { // Tails up to the right
        for (int i = 0; i < 18; ++i) {
            const float t = static_cast<float>(i) / 18.0f, u = static_cast<float>(i + 1) / 18.0f;
            c.line({{x + l * t * 0.86f, y - l * t * 0.42f}, {x + l * u * 0.86f, y - l * u * 0.42f}}, 2.6f * (1.0f - t) + 0.4f, hex(0xe6f0ff), 0.85f * (1.0f - t));
        }
        glow(c, {x, y}, 11.0f, hex(0xbcd8ff), 0.9f);
        c.disc({x, y}, 2.5f, kWhite);
    }
    Shape hills{{-5, 360}};
    for (int x = -5; x <= 565; x += 6) hills.push_back({static_cast<float>(x), 330.0f - 26.0f * cloud({static_cast<float>(x) * 0.018f, 5.0f}, 4)});
    hills.push_back({565, 360});
    c.polygon(hills, hex(0x07071c));
}

void bolt(Page& c, V2 from, V2 to, float width, int seed, int depth) {
    Shape s{from};
    const int parts = 9;
    for (int i = 1; i < parts; ++i) {
        const float t = static_cast<float>(i) / parts, wild = off(from, to) * 0.10f;
        s.push_back({from.x + (to.x - from.x) * t + wild * (2.0f * hash(seed + i * 3) - 1.0f), from.y + (to.y - from.y) * t + 0.4f * wild * (2.0f * hash(seed + i * 3 + 1) - 1.0f)});
    }
    s.push_back(to);
    for (const auto& [w, a] : {std::pair{9.0f, 0.07f}, {5.0f, 0.15f}, {2.6f, 0.4f}}) c.line(s, width * w, hex(0xa890ff), a);
    c.line(s, width, hex(0xfaf4ff));
    if (depth > 0)
        for (const int i : {2, 4, 6}) {
            const V2 at = s[static_cast<std::size_t>(i)];
            const float lean = (i % 4 == 0 ? 1.0f : -1.0f) * (40.0f + 40.0f * hash(seed + i));
            bolt(c, at, {at.x + lean, at.y + 34.0f + 40.0f * hash(seed + i + 1)}, 0.5f * width, seed + 31 * i, depth - 1);
        }
}

void thunder(Page& c) {
    const V2 heart{418, 96};
    c.ground([&](V2 p) {
        const V2 q{p.x * 0.0105f, p.y * 0.017f};
        const float bend = cloud({q.x + 4.0f, q.y + 9.0f}, 4), n = cloud({q.x + 1.7f * bend, q.y + 1.1f * bend}, 6);
        const float lit = 1.0f - smooth(20.0f, 270.0f, off(p, heart));
        const Rgb dark = along({{0.0f, hex(0x0b0a1e)}, {0.5f, hex(0x231c4c)}, {1.0f, hex(0x4a3a86)}}, smooth(0.25f, 0.78f, n));
        return blend(blend(dark, hex(0xc8b0ff), 0.72f * lit * smooth(0.42f, 0.74f, n)), hex(0x07061a), 0.62f * smooth(230.0f, 350.0f, p.y));
    });
    bolt(c, {436, -6}, {388, 262}, 2.6f, 71, 2);
    bolt(c, {508, 20}, {530, 196}, 1.3f, 137, 1);
    for (int i = 0; i < 130; ++i) { // Rain
        const V2 at{hash(i * 3 + 7) * (kWide + 60.0f), hash(i * 3 + 8) * kHigh};
        const float l = 10.0f + 16.0f * hash(i * 3 + 9);
        c.line({at, {at.x - 0.28f * l, at.y + l}}, 0.8f, hex(0xcfd4ff), 0.16f + 0.16f * hash(i));
    }
}

void flower(Page& c, V2 at, float r, float turn, Rgb petal) {
    for (int i = 0; i < 5; ++i) {
        const float a = turn + 2.0f * kPi * static_cast<float>(i) / 5.0f;
        const V2 m{at.x + 0.56f * r * std::cos(a), at.y + 0.56f * r * std::sin(a)};
        c.shaded({m.x - 0.52f * r, m.y - 0.52f * r}, {m.x + 0.52f * r, m.y + 0.52f * r}, [&](V2 p) { return off(p, m) - 0.50f * r; },
                 [&](V2 p) { return blend(blend(petal, hex(0xb01040), 0.55f), blend(petal, kWhite, 0.30f), std::clamp(off(p, at) / r, 0.0f, 1.0f)); });
    }
    for (int i = 0; i < 9; ++i) {
        const float a = turn + 0.3f + 2.0f * kPi * static_cast<float>(i) / 9.0f, l = 0.46f * r * (0.7f + 0.5f * hash(i));
        const V2 tip{at.x + l * std::cos(a), at.y + l * std::sin(a)};
        c.line({at, tip}, 0.7f, hex(0xffe6a0));
        c.disc(tip, 0.075f * r + 0.3f, hex(0xffd24a));
    }
}

void plumBlossom(Page& c) {
    c.ground([](V2 p) {
        return blend(along({{0.0f, hex(0x5a1c38)}, {0.5f, hex(0x34102a)}, {1.0f, hex(0x140818)}}, 0.86f * off(p, {410.0f, 110.0f}) / 300.0f), hex(0x8a3a5a), 0.30f * smooth(0.52f, 0.75f, cloud({p.x * 0.012f, p.y * 0.02f}, 5)));
    });
    glow(c, {404, 118}, 130.0f, hex(0xffd9c0), 0.42f);
    c.disc({404, 118}, 66.0f, hex(0xffeeda));
    for (const auto& [x, y, r] : {std::array{384.0f, 100.0f, 13.0f}, {424.0f, 134.0f, 18.0f}, {398.0f, 150.0f, 8.0f}, {428.0f, 92.0f, 7.0f}}) c.disc({x, y}, r, hex(0xecd2bc), 0.5f);
    const Rgb bark = hex(0x120a10);
    const auto branch = [&](V2 a, V2 b, V2 d, V2 e, float w0, float w1) {
        const Shape s = curve(a, b, d, e, 40);
        for (std::size_t i = 1; i < s.size(); ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(s.size() - 1), w = w0 + (w1 - w0) * t + 0.9f * (hash(static_cast<int>(i) * 5) - 0.5f);
            c.line({s[i - 1], s[i]}, w, bark);
            c.line({{s[i - 1].x - 0.24f * w, s[i - 1].y - 0.24f * w}, {s[i].x - 0.24f * w, s[i].y - 0.24f * w}}, 0.22f * w, hex(0x6a4450), 0.7f);
        }
    };
    branch({570, 246}, {500, 226}, {470, 150}, {352, 172}, 15.0f, 4.0f);
    branch({470, 176}, {440, 130}, {452, 84}, {500, 52}, 7.0f, 2.0f);
    branch({410, 166}, {372, 150}, {350, 110}, {318, 104}, 5.5f, 1.5f);
    branch({540, 236}, {520, 262}, {470, 246}, {436, 252}, 6.0f, 1.8f);
    branch({352, 172}, {330, 176}, {306, 192}, {282, 184}, 4.0f, 1.4f);
    const Rgb red = hex(0xff5a80), pink = hex(0xffb0c4);
    int i = 0;
    for (const auto& [x, y, r] : {std::array{352.0f, 168.0f, 19.0f}, {318.0f, 104.0f, 15.0f}, {368.0f, 134.0f, 13.0f}, {452.0f, 108.0f, 16.0f}, {500.0f, 52.0f, 17.0f}, {478.0f, 74.0f, 11.0f}, {432.0f, 158.0f, 20.0f}, {472.0f, 182.0f, 15.0f},
                                  {436.0f, 250.0f, 15.0f}, {484.0f, 244.0f, 12.0f}, {284.0f, 184.0f, 13.0f}, {520.0f, 212.0f, 18.0f}, {404.0f, 186.0f, 11.0f}, {312.0f, 186.0f, 9.0f}, {534.0f, 74.0f, 10.0f}})
        flower(c, {x, y}, r, 1.3f * static_cast<float>(i), i % 3 == 1 ? pink : red), ++i;
    for (int k = 0; k < 16; ++k) c.disc({300.0f + 250.0f * hash(k * 3 + 60), 60.0f + 180.0f * hash(k * 3 + 61)}, 2.0f + 2.2f * hash(k + 5), hex(0xd8305c), 0.95f);
}

// ------------------------------------------------------------------------------------------- the rank
void rankBanner(Page& c, rank::Tier tier) {
    const TierColours& k = coloursOf(tier);
    const V2 heart{420, 150};
    const int level = static_cast<int>(tier);
    c.ground([&](V2 p) {
        const float d = off(p, heart) / 420.0f, slant = p.x * 0.80f + p.y * 0.60f;
        Rgb g = blend(k.ground, k.deep, smooth(0.0f, 0.92f, d));
        const float band = std::fmod(slant + 900.0f, 118.0f); // Wide stripes, as on a flag
        g = blend(g, band < 58.0f ? kBlack : k.mid, band < 58.0f ? 0.12f : 0.07f);
        return blend(g, k.deep, 0.60f * smooth(250.0f, 345.0f, p.y));
    });
    if (level >= 3) // Beams from behind the emblem
        for (int i = 0; i < 9 + level; ++i) {
            const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(9 + level) + 0.2f, w = 0.075f;
            c.polygon({heart, {heart.x + 560.0f * std::cos(a - w), heart.y + 560.0f * std::sin(a - w)}, {heart.x + 560.0f * std::cos(a + w), heart.y + 560.0f * std::sin(a + w)}}, k.bright, 0.10f);
        }
    for (int i = 0; i < 1 + level / 2; ++i) { // Rings of light, more of them the higher the tier
        const float r = 118.0f + 22.0f * static_cast<float>(i);
        c.shape({heart.x - r - 3, heart.y - r - 3}, {heart.x + r + 3, heart.y + r + 3}, [&](V2 p) { return std::fabs(off(p, heart) - r) - (i % 2 == 0 ? 1.0f : 0.5f); }, k.bright, 0.42f - 0.06f * static_cast<float>(i));
    }
    const Picture emblem = paintEmblem(tier, std::max(64, static_cast<int>(330.0f / kWide * static_cast<float>(c.pic.w))));
    c.picture(emblem, {heart.x - 165.0f, heart.y - 174.0f}, 330.0f, 0.30f);
    c.shape({}, kAll, [](V2 p) { return std::fabs(roundBox(p, {0.5f * kWide, 0.5f * kHigh}, {0.5f * kWide - kRim - 7.0f, 0.5f * kHigh - kRim - 7.0f}, 16.0f)) - 0.55f; }, k.bright, 0.55f); // A fine line inside the frame
}

} // namespace

bool paintScene(Page& c, std::string_view id, rank::Tier tier) {
    if (id == "ink") inkMountains(c);
    else if (id == "koi") koiPond(c);
    else if (id == "sky") fallingStars(c);
    else if (id == "thunder") thunder(c);
    else if (id == "blossom") plumBlossom(c);
    else if (id == "rank") rankBanner(c, tier);
    else return false;
    return true;
}

// ------------------------------------------------------------------------------------------- rims
Rgb rimGround(std::string_view id, rank::Tier tier, V2 p) {
    const float t = std::clamp(0.5f + ((p.x - 0.5f * kWide) * 0.70f + (p.y - 0.5f * kHigh) * 0.70f) / 640.0f, 0.0f, 1.0f);
    if (id == "scales") return along({{0.0f, hex(0x6a1010)}, {0.5f, hex(0xa81c1c)}, {1.0f, hex(0x5a0c0c)}}, t);
    if (id == "glass") return along({{0.0f, hex(0xbfe8ff)}, {0.3f, hex(0x6fb4ea)}, {0.5f, hex(0xeefaff)}, {0.75f, hex(0x4f8ed2)}, {1.0f, hex(0xc8ecff)}}, t);
    if (id == "lacquer") return along({{0.0f, hex(0x3a0a14)}, {0.5f, hex(0x7a1424)}, {1.0f, hex(0x2c0710)}}, t);
    const TierColours& k = coloursOf(tier);
    return along({{0.0f, k.light}, {0.16f, k.bright}, {0.34f, k.mid}, {0.50f, k.light}, {0.66f, k.mid}, {0.84f, k.dark}, {1.0f, k.bright}}, t);
}

bool paintRim(Page& c, std::string_view id, rank::Tier tier) {
    const auto innerLine = [&](float width, Rgb colour, float grow, float alpha = 1.0f) {
        c.shape({}, kAll, [&](V2 p) { return std::fabs(roundBox(p, {0.5f * kWide, 0.5f * kHigh}, {0.5f * kWide - kRim + grow, 0.5f * kHigh - kRim + grow}, kInnerRound + grow)) - 0.5f * width; }, colour, alpha);
    };
    // All the way round: a point on the outer edge, the way in from there, and a number
    const auto around = [&](float step, auto draw) {
        const float w = kWide - 2.0f * kOuterRound, h = kHigh - 2.0f * kOuterRound, bend = 0.5f * kPi * kOuterRound, all = 2.0f * (w + h) + 4.0f * bend;
        const int n = 2 * static_cast<int>(0.5f * all / step);
        for (int i = 0; i < n; ++i) {
            float at = all * static_cast<float>(i) / static_cast<float>(n);
            for (int side = 0; side < 4; ++side) {
                const float a = 0.5f * kPi * static_cast<float>(side), straight = side % 2 == 0 ? w : h; // Clockwise from the top left
                const V2 go{std::cos(a), std::sin(a)}, in{-go.y, go.x};
                const V2 from{side == 0 || side == 3 ? kOuterRound : kWide - kOuterRound, side < 2 ? kOuterRound : kHigh - kOuterRound};
                if (at < straight) {
                    draw(V2{from.x + go.x * at - in.x * kOuterRound, from.y + go.y * at - in.y * kOuterRound}, in, i);
                    break;
                }
                at -= straight;
                if (at < bend) {
                    const float b = a + at / kOuterRound;
                    const V2 middle{from.x + go.x * straight, from.y + go.y * straight}, inward{-std::sin(b), std::cos(b)};
                    draw(V2{middle.x - inward.x * kOuterRound, middle.y - inward.y * kOuterRound}, inward, i);
                    break;
                }
                at -= bend;
            }
        }
    };
    const auto at = [](V2 edge, V2 in, float along_, float deep) { return V2{edge.x + in.x * deep - in.y * along_, edge.y + in.y * deep + in.x * along_}; };
    if (id == "scales") { // Gold scales over red, one row on the other
        around(9.0f, [&](V2 e, V2 in, int) {
            for (const float deep : {7.6f, 2.2f})
                for (const float s : {deep > 5.0f ? 0.0f : 4.5f}) {
                    const V2 m = at(e, in, s, deep - 2.2f);
                    c.disc(m, 5.0f, hex(0x5a2a04)), c.disc(m, 4.3f, hex(0xe0a22a)), c.disc({m.x - 0.8f, m.y - 1.0f}, 2.6f, hex(0xffe9a0), 0.85f);
                }
        });
        innerLine(1.8f, hex(0xffd766), 0.6f);
    } else if (id == "glass") { // Facets
        around(14.0f, [&](V2 e, V2 in, int i) {
            c.polygon({at(e, in, -7, 0), at(e, in, 7, 0), at(e, in, 0, kRim)}, i % 2 == 0 ? kWhite : hex(0x2c6fc0), 0.42f);
            c.line({at(e, in, -7, 0), at(e, in, 0, kRim), at(e, in, 7, 0)}, 0.8f, kWhite, 0.85f);
        });
        innerLine(1.4f, kWhite, 0.4f, 0.9f);
    } else if (id == "lacquer") { // Black and red, with a gold line and blossom at two corners
        innerLine(1.5f, hex(0xf0c35a), 0.8f), innerLine(0.8f, hex(0xf0c35a), 6.6f, 0.8f);
        const Rgb gold = hex(0xf0c35a);
        const Shape twig = curve({12, 150}, {4, 90}, {8, 26}, {96, 6}, 30);
        for (const bool other : {false, true}) {
            Shape s = twig;
            if (other)
                for (V2& v : s) v = {kWide - v.x, kHigh - v.y};
            c.line(s, 2.2f, gold);
            for (const std::size_t i : {3u, 9u, 14u, 18u, 23u, 28u}) flower(c, s[i], i % 2 == 0 ? 7.2f : 9.2f, static_cast<float>(i), i % 2 == 0 ? hex(0xffd0da) : hex(0xff6a88));
        }
    } else if (id == "rank") {
        const TierColours& k = coloursOf(tier);
        const int level = static_cast<int>(tier);
        innerLine(1.4f, k.dark, 0.6f);
        innerLine(0.9f, k.light, 5.0f, 0.8f);
        const auto gem = [&](V2 m, float r, Rgb colour) {
            c.polygon({{m.x, m.y - r - 1.6f}, {m.x + r + 1.6f, m.y}, {m.x, m.y + r + 1.6f}, {m.x - r - 1.6f, m.y}}, k.deep);
            c.polygon({{m.x, m.y - r}, {m.x + r, m.y}, {m.x, m.y + r}, {m.x - r, m.y}}, colour);
            c.polygon({{m.x, m.y - r}, {m.x - r, m.y}, m}, blend(colour, kWhite, 0.65f));
        };
        const float m = 0.5f * kRim;
        if (level >= 1)
            for (const V2 v : {V2{0.5f * kWide, m}, V2{0.5f * kWide, kHigh - m}, V2{m, 0.5f * kHigh}, V2{kWide - m, 0.5f * kHigh}}) gem(v, level >= 5 ? 7.5f : 5.0f, level >= 6 ? hex(0xff4f90) : k.light);
        if (level >= 2) // Feathers from every corner, more of them the higher the tier, held by a stone
            for (int corner = 0; corner < 4; ++corner) {
                const auto place = [corner](V2 v) { return V2{corner % 2 == 1 ? kWide - v.x : v.x, corner > 1 ? kHigh - v.y : v.y}; };
                const int feathers = std::min(4, level - 1);
                for (int i = feathers - 1; i >= 0; --i)
                    for (const bool down : {false, true}) {
                        const float a = 0.045f + 0.21f * static_cast<float>(i), l = 40.0f + 6.0f * static_cast<float>(level) - 9.0f * static_cast<float>(i), w = 3.6f + 0.35f * static_cast<float>(level);
                        const V2 root{12.0f, 9.0f + 2.0f * static_cast<float>(i)}, go{std::cos(a), std::sin(a)}, across{-go.y, go.x};
                        const auto put = [&](float along_, float side) {
                            const V2 v{root.x + go.x * along_ * l + across.x * side * w, root.y + go.y * along_ * l + across.y * side * w};
                            return place(down ? V2{v.y, v.x} : v);
                        };
                        const Shape upper{put(0, 0), put(0.22f, -0.75f), put(0.6f, -0.62f), put(1.0f, 0.0f)}, lower{put(0, 0), put(0.22f, 0.9f), put(0.6f, 0.95f), put(1.0f, 0.0f)};
                        Shape edge = upper;
                        edge.insert(edge.end(), lower.rbegin(), lower.rend());
                        c.line(edge, 2.4f, k.deep);
                        c.polygon(lower, blend(k.mid, k.dark, 0.35f)), c.polygon(upper, i % 2 == 0 ? k.light : k.bright);
                    }
                gem(place({13.0f, 13.0f}), 7.0f + 0.5f * static_cast<float>(level), level >= 6 ? hex(0xff4f90) : k.bright);
            }
        if (level >= 4)
            around(26.0f, [&](V2 e, V2 in, int) { c.disc(at(e, in, 0, m), 2.1f, k.deep), c.disc(at(e, in, -0.4f, m - 0.5f), 1.4f, k.light); });
    } else return false;
    return true;
}

} // namespace snooker::card
