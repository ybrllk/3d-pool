#include "app/cues/cue_dragon.hpp"

#include <initializer_list>
#include <vector>

namespace snooker::cues {

namespace {

constexpr Rgb kRed = hex(0x9c0e18), kDeepRed = hex(0x6f0810), kLine = hex(0x4a0a06), kDeepGold = hex(0xb47a22), kLightGold = hex(0xffe9a6);
constexpr float kFerrule = 25.0f;

float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The line down the middle of the body, and how thick it is there.
struct Body {
    float neck, tail, pitch;

    float slope(float x) const { return kRound / pitch * smooth((x - neck) / 70.0f); }
    float y(float x) const { // The slope summed up
        const float u = std::clamp((x - neck) / 70.0f, 0.0f, 1.0f);
        return kFront + 2.0f + kRound / pitch * (70.0f * (u * u * u - 0.5f * u * u * u * u) + std::max(0.0f, x - neck - 70.0f));
    }
    float half(float x) const {
        const float t = (x - neck) / (tail - neck);
        return 10.0f + 5.0f * smooth(t / 0.18f) - 13.0f * smooth((t - 0.55f) / 0.45f);
    }
};

void body(Canvas& c, const Body& b) {
    struct At {
        float across, along, half; // Across: negative on the back, positive on the belly
    };
    const auto at = [&](V2 p) {
        const float m = b.slope(p.x), n = std::sqrt(1.0f + m * m), dy = wrapped(p.y - b.y(p.x));
        return At{dy / n, p.x * n + dy * m / n, b.half(p.x)};
    };
    const auto inside = [&](float d) { return std::clamp(0.5f - d / c.pixel(), 0.0f, 1.0f); };
    const auto fin = [&](const At& a) { // Flames along the back
        const float t = a.along / 11.0f, f = t - std::floor(t);
        return a.half * (1.0f + 0.62f * f * f);
    };
    const float x0 = b.neck - 6.0f;
    c.paint(x0, b.tail, [&](V2 p) { const At a = at(p); return inside(a.across < 0.0f ? -a.across - fin(a) - 1.1f : a.across - a.half - 1.1f); }, [](V2) { return kLine; }, kLacquer);
    c.paint(x0, b.tail, [&](V2 p) { const At a = at(p); return a.across < 0.0f ? inside(-a.across - fin(a)) : 0.0f; }, [](V2) { return hex(0xe0922a); }, kGilt);
    c.paint(x0, b.tail, [&](V2 p) { const At a = at(p); return inside(std::fabs(a.across) - a.half); }, [&](V2 p) {
        const At a = at(p);
        const float t = a.across / a.half;
        if (t > 0.42f) { // Belly: one plate after another
            const float u = a.along / 6.0f + 0.9f * (t - 0.42f), f = u - std::floor(u);
            return t < 0.50f || f < 0.17f ? kDeepGold : blend(kLightGold, kPaleGold, f);
        }
        const float size = a.half * 0.40f, v = a.across / size, row = std::floor(v);
        const float u = a.along / 7.0f + 0.5f * row + 0.5f * std::cos(kPi * (v - row - 0.5f)), f = u - std::floor(u);
        if (f < 0.16f) return hex(0x7a3d0c);
        const Rgb gold = f < 0.6f ? blend(kLightGold, kGold, (f - 0.16f) / 0.44f) : blend(kGold, kDeepGold, (f - 0.6f) / 0.4f);
        return blend(gold, kDeepGold, 0.55f * smooth((-t - 0.3f) / 0.7f)); // Round: darker towards the back
    }, kGilt);
}

// Draws in the dragon's own units about a point, facing left, up towards smaller y.
struct Pen {
    Canvas& c;
    V2 at;
    float kx, ky;

    V2 to(V2 p) const { return {p.x * kx, p.y * ky}; }
    // Lit from above: `colour` in the middle, lighter on top, deeper below.
    void outline(const std::vector<V2>& v, float grow, Rgb colour, uint8_t finish) const {
        V2 lo = v.front(), hi = lo;
        for (const V2& p : v) lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)}, hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
        const float top = lo.y, bottom = hi.y;
        const auto lit = [&](V2 q) {
            if (finish != kGilt) return colour;
            const float t = std::clamp(2.0f * (q.y - top) / (bottom - top) - 1.0f, -1.0f, 1.0f);
            return t < 0.0f ? blend(colour, kLightGold, -0.7f * t) : blend(colour, kDeepGold, 0.75f * t);
        };
        c.shaded(at, {lo.x - grow, lo.y - grow}, {hi.x + grow, hi.y + grow}, [&](V2 q) { return toPolygon(q, v) - grow; }, lit, finish);
    }
    // A closed shape through these points, round or with corners.
    void fill(std::initializer_list<V2> points, Rgb colour, uint8_t finish = kGilt, float edge = 1.0f, bool round = true) const {
        const std::vector<V2> p(points);
        std::vector<V2> v;
        const std::size_t n = p.size();
        for (std::size_t i = 0; i < n; ++i) {
            if (!round) {
                v.push_back(to(p[i]));
                continue;
            }
            const V2 a = p[(i + n - 1) % n], b = p[i], d = p[(i + 1) % n], e = p[(i + 2) % n];
            for (int k = 0; k < 5; ++k) {
                const float t = static_cast<float>(k) / 5.0f, t2 = t * t, t3 = t2 * t;
                const auto mix = [&](float w, float x, float y, float z) {
                    return 0.5f * (2.0f * x + (y - w) * t + (2.0f * w - 5.0f * x + 4.0f * y - z) * t2 + (3.0f * x - w - 3.0f * y + z) * t3);
                };
                v.push_back(to({mix(a.x, b.x, d.x, e.x), mix(a.y, b.y, d.y, e.y)}));
            }
        }
        if (edge > 0.0f) outline(v, edge, kLine, kLacquer);
        outline(v, 0.0f, colour, finish);
    }
    // A stroke that bends by way of `by`, `w0` wide where it starts and `w1` where it ends.
    void lock(V2 a, V2 by, V2 b, float w0, float w1, Rgb colour, uint8_t finish = kGilt, float edge = 0.9f) const {
        constexpr int n = 14;
        std::array<V2, n + 1> v{};
        V2 lo{1e9f, 1e9f}, hi{-1e9f, -1e9f};
        for (int i = 0; i <= n; ++i) {
            const float t = static_cast<float>(i) / n, s = 1.0f - t;
            const V2 p = to({s * s * a.x + 2.0f * s * t * by.x + t * t * b.x, s * s * a.y + 2.0f * s * t * by.y + t * t * b.y});
            v[static_cast<std::size_t>(i)] = p;
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)}, hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
        }
        const auto nearest = [&](V2 q) { // The distance, and how far along
            V2 best{1e9f, 0.0f};
            for (int i = 0; i < n; ++i) {
                const float w = 0.5f * (w0 + (w1 - w0) * (static_cast<float>(i) + 0.5f) / n);
                if (const float d = toSegment(q, v[static_cast<std::size_t>(i)], v[static_cast<std::size_t>(i) + 1]) - w; d < best.x) best = {d, static_cast<float>(i) / n};
            }
            return best;
        };
        const auto distance = [&](V2 q) { return nearest(q).x; };
        const auto lit = [&](V2 q) { return finish == kGilt ? blend(blend(colour, kDeepGold, 0.7f), blend(colour, kLightGold, 0.5f), nearest(q).y * 1.07f) : colour; };
        const float reach = 0.5f * std::max(w0, w1) + edge;
        lo = {lo.x - reach, lo.y - reach}, hi = {hi.x + reach, hi.y + reach};
        if (edge > 0.0f) c.shaded(at, lo, hi, [&](V2 q) { return distance(q) - edge; }, [](V2) { return kLine; }, kLacquer);
        c.shaded(at, lo, hi, distance, lit, finish);
    }
};

void head(const Pen& p) {
    const Rgb copper = hex(0xd07a1e), ivory = hex(0xfff6e0);
    // Mane, from the far locks to the near ones
    struct Lock { V2 from, by, to; float w; Rgb colour; };
    const Lock mane[] = {{{16, -10}, {40, -38}, {80, -30}, 8, copper}, {{16, 14}, {40, 38}, {80, 32}, 8, copper},
                         {{18, -8}, {48, -14}, {92, -26}, 9, kGold},   {{18, 12}, {46, 20}, {90, 26}, 9, kGold},
                         {{20, -5}, {52, -26}, {88, -12}, 8, copper},  {{20, 9}, {52, 26}, {88, 14}, 8, copper},
                         {{20, -2}, {54, 6}, {98, -7}, 9, kPaleGold},  {{20, 6}, {50, -4}, {94, 8}, 8, kGold}};
    for (const Lock& l : mane) p.lock(l.from, l.by, l.to, l.w, 0.8f, l.colour);
    // Antlers
    p.lock({20, -26}, {24, -38}, {40, -44}, 3.8f, 1.2f, kPaleGold);
    p.lock({36, -31}, {44, -39}, {56, -42}, 3.2f, 1.0f, kPaleGold);
    p.lock({3, -15}, {16, -34}, {68, -33}, 7.0f, 1.6f, kPaleGold);
    p.lock({10, -13}, {22, -22}, {34, -18}, 7.0f, 1.0f, kGold); // Ear
    // Lower jaw with its beard
    p.lock({-34, 21}, {-36, 34}, {-20, 40}, 4.5f, 0.8f, kGold);
    p.lock({-24, 23}, {-20, 36}, {-2, 40}, 5, 0.8f, copper);
    p.lock({-12, 23}, {-4, 36}, {18, 38}, 5, 0.8f, kGold);
    p.lock({0, 21}, {10, 33}, {34, 34}, 5, 0.8f, copper);
    p.fill({{20, 6}, {15, 17}, {1, 23}, {-15, 25}, {-29, 24}, {-39, 18}, {-43, 11}, {-36, 13}, {-24, 15}, {-10, 13}, {2, 9}, {11, 4}}, kGold);
    // The open mouth
    p.fill({{13, 3}, {1, 11}, {-14, 15}, {-28, 16}, {-38, 12}, {-46, 0}, {-20, -2}}, hex(0x4a0206), kLacquer, 0.0f);
    p.lock({2, 6}, {-20, 13}, {-37, 3}, 5.0f, 1.6f, hex(0xe23a24), kLacquer, 0.0f);
    // Teeth behind the lip
    p.fill({{-45, -1}, {-37, -1}, {-44, 12}}, ivory, kLacquer, 0.6f, false);
    for (const float x : {-31.0f, -23.0f, -15.0f, -8.0f}) p.fill({{x, -1}, {x + 5, -1}, {x + 1, x < -30.0f ? 8.0f : 6.0f}}, ivory, kLacquer, 0.5f, false);
    p.fill({{-37, 14}, {-31, 15}, {-37, 4}}, ivory, kLacquer, 0.6f, false);
    for (const float x : {-25.0f, -17.0f, -9.0f}) p.fill({{x, 16 - 0.1f * (x + 25)}, {x + 5, 15 - 0.1f * (x + 25)}, {x + 1, 10}}, ivory, kLacquer, 0.5f, false);
    // Upper jaw and brow
    p.fill({{-57, -5}, {-54, -13}, {-47, -17}, {-40, -14}, {-34, -8}, {-26, -8}, {-19, -12}, {-12, -17}, {-2, -19}, {9, -16}, {18, -10}, {23, -2}, {20, 7}, {11, 9}, {3, 4}, {-7, 1}, {-18, 0}, {-29, 2}, {-38, -1}, {-46, 2}, {-54, 1}}, kPaleGold);
    // Frill of the cheek
    p.lock({12, -5}, {24, -12}, {44, -13}, 6.5f, 0.8f, kGold);
    p.lock({11, 7}, {22, 15}, {42, 16}, 6.5f, 0.8f, kGold);
    p.lock({10, 1}, {26, 0}, {50, 2}, 7.5f, 0.8f, kPaleGold);
    // Folds of the nose and the lips
    for (const float x : {-35.0f, -30.0f, -25.0f}) p.lock({x, -7}, {x + 3, -4}, {x + 1, -1}, 1.1f, 0.6f, kLine, kLacquer, 0.0f);
    p.lock({-54, -2}, {-46, -4}, {-39, -3}, 1.2f, 0.6f, kLine, kLacquer, 0.0f);
    p.lock({-51, -11}, {-43, -18}, {-37, -9}, 4.0f, 1.6f, kGold);
    p.fill({{-50, -7}, {-46, -10}, {-43, -6}, {-47, -5}}, kLine, kLacquer, 0.0f);
    // Eye, under a brow of flames
    p.fill({{-19, -7}, {-13, -12}, {-5, -10}, {-3, -6}, {-9, -3}, {-15, -4}}, ivory, kLacquer, 1.0f);
    p.fill({{-15, -8}, {-12, -11}, {-8, -9}, {-8, -5}, {-12, -4}}, hex(0xc4161c), kLacquer, 0.0f);
    p.fill({{-13, -8}, {-11, -10}, {-10, -7}, {-11, -5}}, hex(0x120204), kLacquer, 0.0f);
    p.lock({-6, -15}, {4, -26}, {22, -25}, 4.5f, 0.8f, copper);
    p.lock({-23, -8}, {-12, -20}, {10, -17}, 5.5f, 0.9f, copper);
    // Whiskers
    p.lock({-50, -8}, {-74, -34}, {-26, -36}, 2.6f, 0.8f, kPaleGold, kGilt, 0.7f);
    p.lock({-46, 3}, {-72, 30}, {-34, 33}, 2.4f, 0.8f, kPaleGold, kGilt, 0.7f);
}

void pearl(Canvas& c, V2 at, float r) {
    const Pen p{c, at, 1.0f, 1.0f};
    for (int i = 0; i < 5; ++i) { // Its flames trail towards the tip
        const float y = (static_cast<float>(i) - 2.0f) * 0.42f * r;
        p.lock({-0.4f * r, y}, {-1.6f * r, 1.9f * y}, {-(3.4f - 0.5f * std::fabs(static_cast<float>(i) - 2.0f)) * r, 1.1f * y}, 0.62f * r, 0.6f, i % 2 == 0 ? kPaleGold : hex(0xe0922a));
    }
    c.shape(at, {r + 1.2f, r + 1.2f}, [&](V2 q) { return away(q.x, q.y) - r - 1.2f; }, kLine, kLacquer);
    c.shape(at, {r, r}, [&](V2 q) { return away(q.x, q.y) - r; }, hex(0xfff3d2), kLacquer);
    c.shape({at.x + 0.15f * r, at.y + 0.15f * r}, {0.62f * r, 0.62f * r}, [&](V2 q) { return std::fabs(away(q.x, q.y) - 0.45f * r) - 0.10f * r; }, hex(0xe8a53a), kLacquer);
}

// A leg reaching forward from the belly above it, with five claws.
void leg(Canvas& c, V2 at, float k) {
    const Pen p{c, at, k, k};
    const Rgb ivory = hex(0xfff0c8), copper = hex(0xd07a1e);
    for (const float y : {-10.0f, -3.0f, 4.0f}) p.lock({26, y - 6}, {40, y + 2}, {58, y - 1}, 5, 0.8f, copper); // Flames at the elbow
    p.lock({54, -31}, {34, -8}, {4, 0}, 17, 8, kGold);
    for (const V2& s : {V2{40, -20}, V2{32, -14}, V2{24, -9}, V2{16, -5}}) p.lock({s.x - 4, s.y - 4}, {s.x - 2, s.y + 3}, {s.x + 5, s.y + 4}, 1.0f, 0.6f, hex(0x7a3d0c), kLacquer, 0.0f);
    for (const V2& t : {V2{16, -16}, V2{-12, -18}, V2{-24, -8}, V2{-25, 5}, V2{-13, 15}}) {
        const V2 by{0.55f * t.x, 0.25f * t.y - (t.y > 0 ? -4.0f : 4.0f)};
        p.lock({4, 0}, by, t, 5.5f, 3.0f, kPaleGold);
        p.lock({t.x * 0.88f, t.y * 0.88f}, {t.x * 1.2f, t.y * 1.05f}, {t.x * 1.32f, t.y * 1.6f}, 3.2f, 0.6f, ivory, kLacquer, 0.7f);
    }
}

// A gold cloud with its wake.
void drift(Canvas& c, V2 at, float k) {
    const Pen p{c, at, k, k};
    for (const V2& s : {V2{0, 14}, V2{-14, 5}, V2{-4, -4}}) p.lock({22 + s.x, s.y}, {50 + s.x, s.y + 9}, {84 + s.x, s.y - 2}, 4.0f, 0.9f, kGold, kGilt, 0.0f);
    c.shape({at.x, at.y - 2.0f * k}, {42.0f * k, 18.0f * k}, [&](V2 q) { return (away(q.x / 38.0f, (q.y - 4.0f * k) / 15.0f) / k - 1.0f) * 15.0f * k; }, kRed, kLacquer);
    cloud(c, at, k, kPaleGold, kGilt);
}

// A row of square spirals between two lines.
void fret(Canvas& c, float x0, float x1) {
    c.band(x0, x1, kDeepRed, kLacquer);
    c.band(x0, x0 + 1.6f, kPaleGold, kMetal);
    c.band(x1 - 1.6f, x1, kPaleGold, kMetal);
    constexpr int n = 8;
    const float side = kRound / n, k = (x1 - x0 - 5.5f) / 10.0f;
    for (int i = 0; i < n; ++i) {
        static constexpr std::array<V2, 7> v{{{-5, -5}, {5, -5}, {5, 3.4f}, {-2.4f, 3.4f}, {-2.4f, -1.6f}, {1.6f, -1.6f}, {1.6f, 0.6f}}};
        c.shape({0.5f * (x0 + x1), side * (static_cast<float>(i) + 0.5f)}, {5.0f * k + 1.0f, 0.5f * side}, [&](V2 q) {
            float d = 1e9f;
            for (std::size_t j = 1; j < v.size(); ++j) d = std::min(d, toSegment(q, {v[j - 1].x * k, v[j - 1].y * side / 11.0f}, {v[j].x * k, v[j].y * side / 11.0f}));
            return d - 0.55f;
        }, kPaleGold, kMetal);
    }
}

} // namespace

void paintDragon(Canvas& c, const DragonCue& cue) {
    const bool small = cue.joint <= 0.0f;
    const float k = small ? 0.62f : 1.05f;
    const Body b{cue.nose + 72.0f * k, cue.end - (small ? 34.0f : 70.0f), cue.pitch};
    c.band(-5.0f, cue.end + 5.0f, kRed, kLacquer);
    // Clouds in the lacquer itself, hardly lighter than the ground
    int i = 0;
    for (float x = 30.0f; x < cue.end; x += 31.0f, ++i)
        for (int row = 0; row < 2; ++row) cloud(c, {x, kFront + kRound * (0.5f * static_cast<float>(row) + (i % 2 == 0 ? 0.0f : 0.25f))}, 0.42f, hex(0xb8202a));
    // Gold ones where the body leaves room: opposite it
    const auto gap = [&](float x) { return V2{x, b.y(x) + 0.5f * kRound}; };
    i = 0; // Seen from the front, a claw comes first, and so does every other of what follows
    const int hind = static_cast<int>(std::lround(0.42f * (b.tail - b.neck) / cue.pitch)) * 2;
    for (float x = b.neck + 0.78f * cue.pitch; x < b.tail - 10.0f; x += 0.5f * cue.pitch, ++i) {
        if (i < 2 || (!small && (i == hind || i == hind + 1))) leg(c, gap(x), small ? 0.52f : 0.74f);
        else drift(c, gap(x), small ? 0.36f : 0.52f);
    }
    body(c, b);
    const Pen end{c, {b.tail, b.y(b.tail)}, k, k}; // The tail's tuft
    for (const float y : {-1.0f, 1.0f, -0.5f, 0.5f, 0.0f}) end.lock({-6, 0}, {12, 16 * y}, {46 - 12 * std::fabs(y), 20 * y + 6}, 7, 0.8f, std::fabs(y) == 0.5f ? hex(0xd07a1e) : kPaleGold);
    head({c, {cue.nose + 57.0f * k, kFront}, k, k * (small ? 0.88f : 0.90f)});
    pearl(c, {cue.nose - 26.0f * k, kFront}, 8.5f * k);
    if (!small) {
        for (float x = kFerrule + 45.0f; x < cue.nose - 70.0f; x += 42.0f) cloud(c, {x, kFront}, 0.36f, kPaleGold, kGilt);
        c.band(-5.0f, kFerrule, kGold, kMetal);
        fret(c, kFerrule, kFerrule + 14.0f);
        c.band(cue.joint - 6.0f, cue.joint + 9.0f, kPaleGold, kMetal);
        c.band(cue.joint - 0.6f, cue.joint + 0.6f, kLine, kLacquer);
    }
    const float cap = small ? 9.0f : 22.0f;
    fret(c, cue.end - cap - (small ? 9.0f : 16.0f), cue.end - cap);
    c.band(cue.end - cap, cue.end + 5.0f, kGold, kMetal);
}

} // namespace snooker::cues
