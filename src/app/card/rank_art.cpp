#include "app/card/rank_art.hpp"

#include "app/card/card_page.hpp"

#include <array>

namespace snooker::card {

namespace {

using namespace paint;
using rank::Tier;

constexpr V2 kC{kEmblemX, kEmblemY};
constexpr Rgb kInk = hex(0x0b0a10);

V2 around(float degrees, float r, V2 c = kC) { // 0 to the right, 90 up
    const float a = degrees * kPi / 180.0f;
    return {c.x + r * std::cos(a), c.y - r * std::sin(a)};
}

class Emblem {
public:
    Emblem(Tier tier, int size) : page(size, size, kEmblem), look(coloursOf(tier)) {}
    Page page;
    const TierColours& look;

    // Polished metal: light from the upper left, with a dark band across
    Rgb metal(V2 p, float turn = 0.0f) const {
        const float t = std::clamp(0.5f + ((p.x - kC.x) * 0.45f + (p.y - kC.y) * 0.9f) / 420.0f + 0.10f * std::sin((p.x - p.y) * 0.035f + turn), 0.0f, 1.0f);
        return along({{0.0f, look.light}, {0.22f, look.bright}, {0.45f, look.mid}, {0.56f, look.bright}, {0.80f, look.dark}, {1.0f, look.mid}}, t);
    }
    // A piece of it, with a dark line round and a light edge at the top
    void piece(const Shape& s, float turn = 0.0f, float edge = 5.0f) {
        Shape round = s;
        round.push_back(s.front());
        page.line(round, edge * 2.0f, kInk);
        V2 lo = s.front(), hi = lo;
        for (const V2& v : s) lo = {std::min(lo.x, v.x), std::min(lo.y, v.y)}, hi = {std::max(hi.x, v.x), std::max(hi.y, v.y)};
        const auto distance = [&](V2 p) { return toPolygon(p, s); };
        page.shaded(lo, hi, distance, [&](V2 p) { return metal(p, turn); });
        page.shaded(lo, hi, [&](V2 p) { return std::max(toPolygon(p, s), -toPolygon({p.x + 2.4f, p.y + 3.4f}, s)); }, [&](V2) { return look.light; }, 0.85f);
        page.shaded(lo, hi, [&](V2 p) { return std::max(toPolygon(p, s), -toPolygon({p.x - 2.0f, p.y - 3.0f}, s)); }, [&](V2) { return look.dark; }, 0.7f);
    }
    void ring(float r, float width, float turn = 0.0f) {
        const auto band = [&](float grow) { return [=](V2 p) { return std::fabs(std::hypot(p.x - kC.x, p.y - kC.y) - r) - 0.5f * width - grow; }; };
        const V2 lo{kC.x - r - width, kC.y - r - width}, hi{kC.x + r + width, kC.y + r + width};
        page.shaded(lo, hi, [&](V2 p) { return std::hypot(p.x - kC.x, p.y - kC.y) - r; }, // The ball lies in a dark hollow
                    [&](V2 p) { return blend(look.deep, look.ground, std::clamp((std::hypot(p.x - kC.x, p.y - kC.y) - kEmblemBall) / 40.0f, 0.0f, 0.55f)); });
        page.shape(lo, hi, band(5.0f), kInk);
        page.shaded(lo, hi, band(0.0f), [&](V2 p) {
            const float d = (std::hypot(p.x - kC.x, p.y - kC.y) - r) / (0.5f * width); // -1 inner edge, 1 outer one
            const Rgb m = metal(p, turn);
            return d > 0.55f ? blend(m, look.light, 0.45f) : d < -0.55f ? blend(m, look.dark, 0.6f) : m;
        });
    }
    // Feathers from the ring outwards on both sides, the long ones on top.
    void wings(int feathers, float longest, float from, float to, float thick) {
        for (const float side : {-1.0f, 1.0f})
            for (int i = 0; i < feathers; ++i) {
                const float t = feathers > 1 ? static_cast<float>(i) / static_cast<float>(feathers - 1) : 0.0f; // 0 the lowest
                const float a = from + (to - from) * t, reach = longest * (0.52f + 0.48f * t);
                const V2 root = around(a - 6.0f, 96.0f), tip = around(a + 13.0f, 118.0f + reach);
                const V2 bendUp = around(a + 20.0f, 100.0f + 0.62f * reach), bendDown = around(a + 0.0f, 112.0f + 0.66f * reach);
                const V2 out{std::cos(a * kPi / 180.0f), -std::sin(a * kPi / 180.0f)}, up{-out.y * -1.0f, out.x * -1.0f};
                const V2 rootUp{root.x - up.x * thick, root.y - up.y * thick};
                Shape s = curve(root, bendDown, {tip.x - 0.20f * reach * out.x, tip.y - 0.20f * reach * out.y + 0.18f * thick}, tip, 16);
                const Shape back = curve(tip, {bendUp.x + 0.10f * reach * out.x, bendUp.y}, bendUp, rootUp, 16);
                s.insert(s.end(), back.begin(), back.end());
                if (side < 0.0f)
                    for (V2& v : s) v.x = 2.0f * kC.x - v.x;
                piece(s, 1.7f * static_cast<float>(i), 4.0f);
            }
    }
    // Two cues crossed behind it.
    void cues(float reach) {
        for (const float a : {52.0f, 128.0f}) {
            const V2 tip = around(a, reach), butt = around(a + 180.0f, reach * 0.94f);
            const V2 along1{(butt.x - tip.x), (butt.y - tip.y)};
            const float len = std::hypot(along1.x, along1.y);
            const V2 d{along1.x / len, along1.y / len}, n{-d.y, d.x};
            const auto at = [&](float t, float w) { return V2{tip.x + along1.x * t + n.x * w, tip.y + along1.y * t + n.y * w}; };
            const auto part = [&](float t0, float w0, float t1, float w1, Rgb c, Rgb lit) {
                page.polygon({at(t0, -w0), at(t1, -w1), at(t1, w1), at(t0, w0)}, c);
                page.polygon({at(t0, -0.55f * w0), at(t1, -0.55f * w1), at(t1, 0.0f), at(t0, 0.0f)}, lit, 0.7f);
            };
            page.polygon({at(-0.012f, -10.0f), at(1.01f, -15.5f), at(1.01f, 15.5f), at(-0.012f, 10.0f)}, kInk);
            part(0.0f, 5.0f, 0.55f, 8.5f, hex(0xe9cf9c), hex(0xfff1cf));
            part(0.55f, 8.5f, 1.0f, 11.5f, look.dark, look.mid);
            part(0.54f, 8.6f, 0.57f, 8.8f, look.light, kWhite2);
            part(0.94f, 11.2f, 0.965f, 11.4f, look.light, kWhite2);
            part(-0.004f, 5.0f, 0.02f, 5.2f, hex(0x4aa3ff), hex(0x9cd0ff));
        }
    }
    void leaf(V2 at, float degrees, float length, float width, float turn) {
        const float a = degrees * kPi / 180.0f;
        const V2 d{std::cos(a), -std::sin(a)}, n{-d.y, d.x};
        const V2 tip{at.x + d.x * length, at.y + d.y * length};
        Shape s = curve(at, {at.x + d.x * length * 0.25f + n.x * width, at.y + d.y * length * 0.25f + n.y * width},
                        {at.x + d.x * length * 0.75f + n.x * width * 0.8f, at.y + d.y * length * 0.75f + n.y * width * 0.8f}, tip, 10);
        const Shape back = curve(tip, {at.x + d.x * length * 0.75f - n.x * width * 0.8f, at.y + d.y * length * 0.75f - n.y * width * 0.8f},
                                 {at.x + d.x * length * 0.25f - n.x * width, at.y + d.y * length * 0.25f - n.y * width}, at, 10);
        s.insert(s.end(), back.begin(), back.end());
        piece(s, turn, 3.2f);
    }
    void laurel(float r, int leaves, float from, float to, float length) { // Up both sides from below
        for (const float side : {-1.0f, 1.0f}) {
            Shape stem;
            const auto mirrored = [&](V2 v) { return side < 0.0f ? V2{2.0f * kC.x - v.x, v.y} : v; };
            for (int i = 0; i <= 24; ++i) stem.push_back(mirrored(around(from + (to - from) * static_cast<float>(i) / 24.0f, r)));
            page.line(stem, 12.0f, kInk);
            page.line(stem, 5.0f, look.mid);
            for (int i = 0; i < leaves; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(leaves), a = from + (to - from) * (t + 0.04f), k = length * (1.0f - 0.35f * t);
                for (const float lean : {34.0f, -30.0f}) {
                    const float heading = a + 90.0f - lean;
                    leaf(mirrored(around(a, r)), side < 0.0f ? 180.0f - heading : heading, k, 0.27f * k, static_cast<float>(i));
                }
            }
            leaf(mirrored(around(to, r)), side < 0.0f ? 180.0f - (to + 90.0f) : to + 90.0f, 0.7f * length, 0.18f * length, 1.0f);
        }
    }
    void gem(V2 at, float r, Rgb colour) { // Cut, in a small setting
        page.polygon(diamond(at, r + 6.0f), kInk);
        page.polygon(diamond(at, r + 1.5f), look.light);
        page.polygon({{at.x, at.y - r}, {at.x + 0.8f * r, at.y}, at}, blend(colour, kWhite2, 0.25f));
        page.polygon({{at.x, at.y - r}, {at.x - 0.8f * r, at.y}, at}, blend(colour, kWhite2, 0.6f));
        page.polygon({{at.x, at.y + r}, {at.x + 0.8f * r, at.y}, at}, blend(colour, kInk, 0.45f));
        page.polygon({{at.x, at.y + r}, {at.x - 0.8f * r, at.y}, at}, colour);
    }
    static Shape diamond(V2 at, float r) { return {{at.x, at.y - r}, {at.x + 0.8f * r, at.y}, {at.x, at.y + r}, {at.x - 0.8f * r, at.y}}; }
    void crown(float y, float wide, float high, int points, Rgb stone) {
        const float x0 = kC.x - 0.5f * wide;
        Shape s{{x0 + 0.06f * wide, y}, {x0, y - 0.62f * high}};
        for (int i = 0; i < points; ++i) {
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(points), mid = 1.0f - std::fabs(2.0f * t - 1.0f);
            const float dip = x0 + wide * (static_cast<float>(i) + 0.02f) / static_cast<float>(points);
            if (i > 0) s.push_back({dip, y - 0.34f * high});
            s.push_back({x0 + wide * t, y - high * (0.72f + 0.34f * mid)});
        }
        s.push_back({x0 + wide, y - 0.62f * high});
        s.push_back({x0 + 0.94f * wide, y});
        piece(s, 0.6f, 5.0f);
        const Shape band{{x0 + 0.05f * wide, y - 0.02f * high}, {x0 + 0.95f * wide, y - 0.02f * high}, {x0 + 0.94f * wide, y + 0.20f * high}, {x0 + 0.06f * wide, y + 0.20f * high}};
        piece(band, 2.0f, 4.0f);
        for (int i = 0; i < points; ++i) { // A ball on every point
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(points), mid = 1.0f - std::fabs(2.0f * t - 1.0f);
            const V2 at{x0 + wide * t, y - high * (0.74f + 0.34f * mid) - 5.0f};
            page.disc(at, 10.5f, kInk), page.disc(at, 7.5f, stone), page.disc({at.x - 2.2f, at.y - 2.4f}, 2.4f, kWhite2, 0.9f);
        }
    }
    void ball(Rgb body, Rgb lit, float shine) {
        const float r = kEmblemBall;
        page.disc(kC, r + 6.0f, kInk);
        page.shaded({kC.x - r, kC.y - r}, {kC.x + r, kC.y + r}, [&](V2 p) { return std::hypot(p.x - kC.x, p.y - kC.y) - r; }, [&](V2 p) {
            const float x = (p.x - kC.x) / r, y = (p.y - kC.y) / r, z = std::sqrt(std::max(0.0f, 1.0f - x * x - y * y));
            const float light = std::max(0.0f, -0.45f * x - 0.62f * y + 0.64f * z), under = std::max(0.0f, y) * (1.0f - z);
            Rgb c = blend(blend(body, kInk, 0.72f), body, std::clamp(light * 1.35f, 0.0f, 1.0f));
            c = blend(c, lit, std::clamp(std::pow(light, 3.0f) * 0.75f, 0.0f, 1.0f));
            c = blend(c, look.glow, 0.55f * under);
            const float spot = std::max(0.0f, -0.52f * x - 0.66f * y + 0.54f * z);
            return blend(c, kWhite2, std::clamp(std::pow(spot, 38.0f) * shine, 0.0f, 1.0f));
        });
        page.disc(kC, 0.47f * r, kInk, 0.35f);
        page.disc(kC, 0.44f * r, hex(0xfaf6ea));
    }
    static constexpr Rgb kWhite2{255, 255, 255};
};

} // namespace

const TierColours& coloursOf(Tier tier) {
    static constexpr std::array<TierColours, rank::kTiers> kAll{{
        {hex(0x2a5d92), hex(0x5ea2da), hex(0xa8d8ff), hex(0xeef8ff), hex(0x7cc4ff), hex(0x2f6da8), hex(0x0e2440)}, // Chalk
        {hex(0x5a2a10), hex(0xb0662c), hex(0xe9a462), hex(0xffe3bd), hex(0xff9a4a), hex(0x8a4a1e), hex(0x2a1208)}, // Bronze
        {hex(0x4b5668), hex(0x97a5ba), hex(0xdbe4f0), hex(0xffffff), hex(0xcfe2ff), hex(0x64748c), hex(0x181e2b)}, // Silver
        {hex(0x8a5208), hex(0xe0a01e), hex(0xffd766), hex(0xfff6cf), hex(0xffc93c), hex(0xa86c0c), hex(0x2e1a04)}, // Gold
        {hex(0x0a4a34), hex(0x1f9a68), hex(0x7be0ae), hex(0xe2ffee), hex(0x3cf0a0), hex(0x0f7a52), hex(0x04251a)}, // Jade
        {hex(0x1d3f9c), hex(0x4f9bf0), hex(0xa9ecff), hex(0xffffff), hex(0x6fe6ff), hex(0x2a58c8), hex(0x0b123c)}, // Diamond
        {hex(0x4a0f6e), hex(0xb13ae0), hex(0xf09cff), hex(0xfff0ff), hex(0xff5ad0), hex(0x7a1c9c), hex(0x1e062e)}, // Master
        {hex(0x5e3a06), hex(0xd99a24), hex(0xffe08a), hex(0xfffbe4), hex(0xffb020), hex(0x3a2408), hex(0x060507)}, // Black Eight
    }};
    return kAll[static_cast<std::size_t>(tier)];
}

cues::Picture paintEmblem(Tier tier, int size) {
    Emblem e(tier, size);
    const TierColours& c = e.look;
    switch (tier) {
        case Tier::Chalk: { // A ring drawn by hand, not quite closed
            Shape stroke;
            for (int i = 0; i <= 90; ++i) stroke.push_back(around(118.0f + 338.0f * static_cast<float>(i) / 90.0f, 118.0f + 6.0f * std::sin(static_cast<float>(i) * 0.16f)));
            e.page.line(stroke, 27.0f, kInk);
            e.page.line(stroke, 17.0f, c.bright);
            for (int i = 0; i < 260; ++i) { // Dust
                const float a = 360.0f * hash(i * 3 + 1), r = 118.0f + 26.0f * (hash(i * 3 + 2) - 0.5f);
                e.page.disc(around(a, r), 1.0f + 2.4f * hash(i * 3 + 5), i % 3 == 0 ? c.light : c.mid, 0.5f);
            }
            e.ball(hex(0x4f97d6), hex(0xbfe4ff), 0.35f); // Dull, as the cube is
            break;
        }
        case Tier::Bronze:
            e.ring(116.0f, 26.0f);
            for (const float a : {45.0f, 135.0f, 225.0f, 315.0f}) { // Rivets
                const V2 at = around(a, 116.0f);
                e.page.disc(at, 11.0f, kInk), e.page.disc(at, 8.0f, c.bright), e.page.disc({at.x - 2.0f, at.y - 2.5f}, 3.0f, c.light);
            }
            e.ball(hex(0xb56427), hex(0xffc58e), 0.9f);
            break;
        case Tier::Silver:
            e.cues(212.0f);
            e.ring(118.0f, 26.0f);
            for (const float a : {0.0f, 90.0f, 180.0f, 270.0f}) e.piece(Emblem::diamond(around(a, 128.0f), 24.0f), a, 4.0f);
            e.ball(hex(0x8d9bb1), hex(0xffffff), 1.0f);
            break;
        case Tier::Gold:
            e.cues(216.0f);
            e.laurel(152.0f, 7, -78.0f, 48.0f, 62.0f);
            e.ring(116.0f, 24.0f);
            e.gem(around(270.0f, 132.0f), 22.0f, hex(0xd8202c));
            e.ball(hex(0xd69012), hex(0xfff0a8), 1.0f);
            break;
        case Tier::Jade: {
            e.wings(3, 96.0f, -4.0f, 44.0f, 40.0f);
            e.laurel(158.0f, 6, -82.0f, -22.0f, 52.0f);
            e.ring(120.0f, 34.0f);
            for (int i = 0; i < 16; ++i) { // Carved, as an old jade ring
                const V2 at = around(22.5f * static_cast<float>(i) + 11.0f, 120.0f);
                e.page.disc(at, 6.6f, c.dark), e.page.disc({at.x + 1.0f, at.y + 1.2f}, 4.6f, c.bright);
            }
            e.gem(around(90.0f, 140.0f), 25.0f, hex(0xffcf4a));
            e.ball(hex(0x14845a), hex(0xb6ffdc), 1.0f);
            break;
        }
        case Tier::Diamond: { // Crystals grown out of the ring
            for (const auto& [a, reach, half] : {std::array{90.0f, 226.0f, 11.0f}, {62.0f, 196.0f, 9.0f}, {118.0f, 196.0f, 9.0f}, {34.0f, 222.0f, 10.0f}, {146.0f, 222.0f, 10.0f}, {6.0f, 190.0f, 9.0f},
                                                 {174.0f, 190.0f, 9.0f}, {-24.0f, 206.0f, 9.0f}, {204.0f, 206.0f, 9.0f}, {-56.0f, 172.0f, 8.0f}, {236.0f, 172.0f, 8.0f}, {270.0f, 204.0f, 10.0f}}) {
                const V2 tip = around(a, reach), left = around(a + half, 0.76f * reach), right = around(a - half, 0.76f * reach), l0 = around(a + 0.8f * half, 100.0f), r0 = around(a - 0.8f * half, 100.0f), mid = around(a - 1.5f, 0.70f * reach), m0 = around(a, 100.0f);
                e.page.line({l0, left, tip, right, r0}, 11.0f, kInk);
                e.page.polygon({l0, left, tip, right, r0}, c.mid);
                e.page.polygon({l0, left, mid, m0}, c.light, 0.92f);
                e.page.polygon({left, tip, mid}, c.bright);
                e.page.polygon({tip, right, mid}, c.dark, 0.85f);
                e.page.polygon({m0, mid, right, r0}, c.dark, 0.35f);
            }
            e.ring(114.0f, 22.0f);
            e.ball(hex(0x2f7be6), hex(0xe6fbff), 1.0f);
            break;
        }
        case Tier::Master:
            e.wings(5, 132.0f, -26.0f, 52.0f, 38.0f);
            e.ring(118.0f, 28.0f);
            e.crown(168.0f, 124.0f, 76.0f, 3, hex(0xffd24a));
            e.gem(around(270.0f, 140.0f), 30.0f, hex(0xff4fc0));
            e.ball(hex(0x8a22b8), hex(0xffc8ff), 1.0f);
            break;
        case Tier::BlackEight:
            e.cues(236.0f);
            e.wings(7, 142.0f, -42.0f, 56.0f, 36.0f);
            e.ring(120.0f, 32.0f);
            for (int i = 0; i < 24; ++i) e.page.disc(around(15.0f * static_cast<float>(i), 120.0f), 3.6f, hex(0x241503));
            e.crown(168.0f, 160.0f, 98.0f, 5, hex(0xe0202c));
            e.gem(around(270.0f, 146.0f), 34.0f, hex(0xe0202c));
            e.gem(around(247.0f, 142.0f), 17.0f, hex(0xffffff));
            e.gem(around(293.0f, 142.0f), 17.0f, hex(0xffffff));
            e.ball(hex(0x17171c), hex(0x6e6e80), 1.0f);
            break;
    }
    return std::move(e.page.pic);
}

} // namespace snooker::card
