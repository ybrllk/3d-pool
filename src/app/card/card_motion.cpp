#include "app/card/card_motion.hpp"

#include "app/card/card_page.hpp"
#include "app/card/rank_art.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace snooker::card {

namespace {

using cues::hex;
using cues::kPi;
using cues::V2;
using Kind = Glint::Kind;

constexpr Rgb kWhite{255, 255, 255};

float part(int i) { return paint::hash(i * 31 + 7); }

float cycle(double t, double length, int i) { // 0 to 1 over and over, each from a place of its own
    const double p = t / length + part(i);
    return static_cast<float>(p - std::floor(p));
}

float rise(float at) { return std::sin(kPi * at); } // In and out again

class Mover {
public:
    Mover(Motion& m, double time) : t(time), out(m) {}
    void add(Glint g) {
        // Nothing past the frame: it fades before it gets there
        const float half = g.kind == Kind::Streak || g.kind == Kind::Light ? 0.0f : 0.5f * g.size;
        const float room = std::min({g.x - half, kWide - half - g.x, g.y - half, kHigh - half - g.y}) - kRim;
        g.alpha *= std::clamp(room / 14.0f, 0.0f, 1.0f);
        if (g.kind == Kind::Star || g.kind == Kind::Spark) g.alpha *= 1.0f - 0.85f * overWriting({g.x, g.y});
        if (g.alpha > 0.01f && g.size > 0.0f && out.count < static_cast<int>(out.all.size())) out.all[static_cast<std::size_t>(out.count++)] = g;
    }
    // Falling (or rising, with a negative way) across the card, swaying
    void drift(int many, Kind kind, double length, float size, float way, float side, Rgb colour, Rgb core, float alpha = 1.0f) {
        for (int i = 0; i < many; ++i) {
            const float at = cycle(t, length * (0.75 + 0.6 * part(i + 40)), i * 3 + 1), y = way > 0.0f ? at : 1.0f - at;
            const float x = part(i * 5 + 2) * kWide + side * at + 14.0f * std::sin(2.0f * kPi * (at * 1.5f + part(i + 9)));
            add({kind, x, y * kHigh, size * (0.6f + 0.8f * part(i + 77)), alpha * std::min(1.0f, 3.0f * rise(at)), 360.0f * (at * (part(i + 3) > 0.5f ? 1.0f : -1.0f) + part(i)), colour, core});
        }
    }
    void twinkle(int many, float size, V2 lo, V2 hi, Rgb colour, float alpha = 1.0f) {
        for (int i = 0; i < many; ++i) {
            const double length = 1.8 + 2.2 * part(i + 60);
            const float at = cycle(t, length, i * 7 + 5);
            const int turn = static_cast<int>(std::floor(t / length + part(i * 7 + 5))); // Somewhere else each time
            const V2 p{lo.x + (hi.x - lo.x) * part(i * 11 + turn * 17), lo.y + (hi.y - lo.y) * part(i * 13 + turn * 19 + 4)};
            add({Kind::Star, p.x, p.y, size * (0.5f + 0.7f * part(i + 30)) * rise(at), alpha * rise(at), 0.0f, colour, kWhite});
        }
    }
    void rings(V2 at, double length, float size, Rgb colour, int i) {
        const float a = cycle(t, length, i);
        add({Kind::Ring, at.x, at.y, size * a, 0.55f * (1.0f - a), 0.0f, colour, colour});
    }
    double t;

private:
    Motion& out;
};

void background(Mover& m, Motion& out, std::string_view id, rank::Tier tier) {
    const double t = m.t;
    if (id == "night" || id == "quietroom") m.twinkle(6, 14.0f, {30, 30}, {530, 250}, hex(0xbfd4ff), 0.7f);
    else if (id == "chalkdust") m.drift(16, Kind::Dust, 9.0, 4.2f, -1.0f, 30.0f, hex(0x9ed0ff), kWhite, 0.55f);
    else if (id == "spotlight") m.drift(14, Kind::Dust, 11.0, 2.8f, 1.0f, 12.0f, hex(0xffe6b0), kWhite, 0.55f);
    else if (id == "firstlight") m.drift(10, Kind::Dust, 10.0, 3.0f, -1.0f, 40.0f, hex(0xffd49a), kWhite, 0.6f);
    else if (id == "lanterns") m.drift(12, Kind::Spark, 7.0, 4.0f, -1.0f, 26.0f, hex(0xff9a3c), hex(0xffe6b8), 0.8f);
    else if (id == "city") {
        m.twinkle(9, 13.0f, {250, 60}, {535, 240}, hex(0xffc86a), 0.8f);
        for (int i = 0; i < 2; ++i) { // Lights along the road
            const float at = cycle(t, 6.5, i);
            m.add({Kind::Streak, 20.0f + 520.0f * at, 256.0f + 5.0f * static_cast<float>(i), 46.0f, 0.5f * rise(at), i == 0 ? 0.0f : 180.0f, i == 0 ? hex(0xff5a6a) : hex(0xfff0c0), kWhite});
        }
    } else if (id == "ink") {
        m.drift(7, Kind::Petal, 13.0, 9.0f, 1.0f, -130.0f, hex(0xd8543a), hex(0xffb090), 0.75f); // Leaves
        const float breath = 0.5f + 0.5f * static_cast<float>(std::sin(t * 0.9));
        m.add({Kind::Light, 396.0f, 104.0f, 190.0f, 0.10f + 0.12f * breath, 0.0f, hex(0xff8a50), hex(0xff8a50)});
    } else if (id == "koi") {
        const std::array<V2, 4> drops{{{438, 182}, {250, 214}, {352, 60}, {180, 120}}};
        for (int i = 0; i < 4; ++i)
            for (int k = 0; k < 2; ++k) m.rings(drops[static_cast<std::size_t>(i)], 5.2, 112.0f, hex(0xc8fff4), i * 9 + 200 + k * 50);
        m.drift(6, Kind::Petal, 16.0, 9.0f, 1.0f, 60.0f, hex(0xffa8c6), kWhite, 0.85f);
        m.twinkle(5, 11.0f, {260, 60}, {520, 250}, hex(0x9ff6e8), 0.6f);
    } else if (id == "sky") {
        m.twinkle(14, 13.0f, {25, 25}, {535, 290}, hex(0xbcd0ff), 0.9f);
        for (int i = 0; i < 3; ++i) { // They fall down to the left
            const double length = 4.6 + 2.1 * i, p = t / length + part(i + 300);
            const float at = static_cast<float>(p - std::floor(p)) * 3.2f; // A short flight, then a rest
            const int turn = static_cast<int>(std::floor(p));
            if (at < 1.0f) m.add({Kind::Streak, 300.0f + 240.0f * part(turn * 3 + i) - 250.0f * at, 20.0f + 90.0f * part(turn * 5 + i) + 122.0f * at, 90.0f, rise(at), 154.0f, hex(0xaed0ff), kWhite});
        }
    } else if (id == "blossom") m.drift(18, Kind::Petal, 9.0, 10.0f, 1.0f, -110.0f, hex(0xff8fb0), hex(0xffe0ea), 0.95f);
    else if (id == "thunder") {
        for (int i = 0; i < 26; ++i) { // Rain
            const float at = cycle(t, 0.8 + 0.5 * part(i + 11), i * 3), x = part(i * 7 + 1) * (kWide + 90.0f);
            m.add({Kind::Streak, x - 0.27f * kHigh * at, at * kHigh, 22.0f, 0.34f, 105.0f, hex(0xcfd6ff), hex(0xe8ecff)});
        }
        const double p = t / 5.3, at = (p - std::floor(p)) * 5.3; // Two flashes, then the dark
        const auto burst = [&](double from) { return at < from ? 0.0 : std::exp(-(at - from) * 9.0); };
        out.flash = static_cast<float>(std::min(1.0, burst(1.6) + 0.7 * burst(1.82)));
    } else if (id == "rank") {
        const TierColours& k = coloursOf(tier);
        const int level = static_cast<int>(tier);
        const float breath = 0.5f + 0.5f * static_cast<float>(std::sin(t * 1.5));
        m.add({Kind::Light, 420.0f, 150.0f, 300.0f, 0.08f + 0.02f * static_cast<float>(level) + 0.10f * breath, 0.0f, k.glow, k.glow});
        if (tier == rank::Tier::Chalk) m.drift(14, Kind::Dust, 9.0, 4.0f, -1.0f, 20.0f, k.light, kWhite, 0.55f);
        else if (tier == rank::Tier::Bronze) m.drift(12, Kind::Spark, 6.0, 3.4f, -1.0f, 24.0f, k.bright, k.light, 0.75f);
        else if (tier == rank::Tier::Silver || tier == rank::Tier::Gold) m.twinkle(7 + 2 * level, 19.0f, {40, 30}, {530, 320}, k.bright);
        else if (tier == rank::Tier::Jade) m.drift(16, Kind::Petal, 9.0, 11.0f, 1.0f, -90.0f, k.bright, k.light, 0.9f);
        else if (tier == rank::Tier::Diamond) m.twinkle(14, 24.0f, {30, 30}, {535, 325}, k.bright), m.drift(12, Kind::Star, 11.0, 9.0f, 1.0f, 40.0f, k.bright, kWhite, 0.8f);
        else m.drift(20 + 4 * (level - 6), Kind::Spark, 5.0, 5.0f, -1.0f, 34.0f, k.bright, k.light, 0.95f), m.twinkle(8, 22.0f, {40, 30}, {530, 300}, k.light);
    }
}

} // namespace

float overWriting(V2 at) {
    const auto near = [&](V2 lo, V2 hi) {
        const float dx = std::max({lo.x - at.x, at.x - hi.x, 0.0f}), dy = std::max({lo.y - at.y, at.y - hi.y, 0.0f});
        return 1.0f - std::clamp(std::hypot(dx, dy) / 16.0f, 0.0f, 1.0f);
    };
    return std::max(near({84.0f, 56.0f}, {390.0f, 94.0f}), near({36.0f, 270.0f}, {300.0f, 316.0f}));
}

V2 onRim(float share, float across) {
    const float inset = 0.5f * kRim * (1.0f + across), round = kOuterRound - inset, w = kWide - 2.0f * kOuterRound, h = kHigh - 2.0f * kOuterRound;
    const float middle = 0.5f * kPi * (kOuterRound - 0.5f * kRim), all = 2.0f * (w + h) + 4.0f * middle; // Measured there, so that a share is one line across
    float at = (share - std::floor(share)) * all;
    for (int side = 0; side < 4; ++side) {
        const float a = 0.5f * kPi * static_cast<float>(side), straight = side % 2 == 0 ? w : h;
        const V2 go{std::cos(a), std::sin(a)}, in{-go.y, go.x};
        const V2 from{side == 0 || side == 3 ? kOuterRound : kWide - kOuterRound, side < 2 ? kOuterRound : kHigh - kOuterRound};
        if (at < straight) return {from.x + go.x * at - in.x * round, from.y + go.y * at - in.y * round};
        at -= straight;
        if (at < middle || side == 3) {
            const float b = a + std::min(at, middle) / middle * 0.5f * kPi;
            return {from.x + go.x * straight + std::sin(b) * round, from.y + go.y * straight - std::cos(b) * round};
        }
        at -= middle;
    }
    return {};
}

Motion motionOf(const Look& chosen, rank::Tier tier, double t) {
    Motion out{};
    const Look look = known(chosen);
    Mover m(out, t);
    background(m, out, itemsOf(Part::Background)[static_cast<std::size_t>(look[1])].id, tier);
    const std::string_view rim = itemsOf(Part::Frame)[static_cast<std::size_t>(look[0])].id;
    double round = 0.0; // s once round
    if (rim == "rank" && tier >= rank::Tier::Silver) round = 8.5 - 0.6 * static_cast<double>(tier), out.gleamColour = coloursOf(tier).light;
    else if (rim == "gold" || rim == "silver" || rim == "scales") round = 7.0, out.gleamColour = {255, 250, 225};
    else if (rim == "glass" || rim == "mended") round = 6.0, out.gleamColour = kWhite;
    else if (rim == "neon") round = 2.6, out.gleamColour = {255, 235, 255};
    if (round > 0.0) out.gleam = static_cast<float>(t / round - std::floor(t / round));
    return out;
}

} // namespace snooker::card
