#include "app/rooms/room_art.hpp"

#include "app/card/card_art.hpp"
#include "app/card/card_items.hpp"
#include "app/card/card_page.hpp"
#include "app/rooms/letters.hpp"

#include <array>

namespace snooker::rooms {

namespace {

using namespace card::paint;

constexpr Rgb kWhite{255, 255, 255}, kBlack{0, 0, 0};

float smooth(float lo, float hi, float v) {
    const float t = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
int wrap(int v, int n) { return ((v % n) + n) % n; }
float chance(int x, int y, int salt) { return hash(x * 7919 + y * 104729 + salt * 31337 + 17); }

// Soft noise in 0..1 that repeats after `nx` by `ny` cells.
float noise(float x, float y, int nx, int ny, int salt) {
    const float fx = std::floor(x), fy = std::floor(y), u0 = x - fx, v0 = y - fy;
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    const float u = u0 * u0 * (3.0f - 2.0f * u0), v = v0 * v0 * (3.0f - 2.0f * v0);
    const auto at = [&](int dx, int dy) { return chance(wrap(ix + dx, nx), wrap(iy + dy, ny), salt); };
    const float top = at(0, 0) + (at(1, 0) - at(0, 0)) * u, low = at(0, 1) + (at(1, 1) - at(0, 1)) * u;
    return top + (low - top) * v;
}
float clouds(V2 share, int cells, int octaves, int salt) { // `share` of the tile, 0..1 each way
    float sum = 0.0f, total = 0.0f, weight = 1.0f;
    for (int o = 0; o < octaves; ++o, cells *= 2, weight *= 0.5f) {
        const auto n = static_cast<float>(cells);
        sum += weight * noise(share.x * n, share.y * n, cells, cells, salt + o);
        total += weight;
    }
    return sum / total;
}
Rgb lit(Rgb c, float k) { // Above 1 it keeps its hue
    const auto m = [k](uint8_t v) { return static_cast<uint8_t>(std::lround(std::clamp(static_cast<float>(v) * k, 0.0f, 255.0f))); };
    return {m(c.r), m(c.g), m(c.b)};
}

// ------------------------------------------------------------------------------------------- club
constexpr Rgb kWalnut = hex(0x6b3f22), kWalnutDark = hex(0x3a1f10), kBrass = hex(0xc79a4b);

Rgb walnut(V2 p, float seed) { // The grain runs along x
    const float warp = 2.6f * noise(p.x * 0.05f + seed, p.y * 0.10f, 4096, 4096, 5);
    const float grain = 0.5f + 0.5f * std::sin(p.y * 1.7f + warp * 3.0f + seed), pore = noise(p.x * 0.6f + seed, p.y * 6.0f, 4096, 4096, 9);
    return blend(kWalnutDark, kWalnut, 0.35f + 0.42f * grain + 0.23f * pore);
}

void herringbone(Page& c) { // Blocks of 10 by 40 cm, 80 by 80 for one round
    c.ground([](V2 p) {
        constexpr int kLong = 4;
        const float x = p.x / 10.0f, y = p.y / 10.0f;
        const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y)), k = wrap(i - j, 2 * kLong);
        const float fx = x - std::floor(x), fy = y - std::floor(y);
        const bool across = k < kLong;
        const float along = across ? static_cast<float>(k) + fx : static_cast<float>(2 * kLong - k - 1) + fy, side = across ? fy : fx;
        const int id = across ? wrap(i - k, 8) * 8 + wrap(j, 8) : 64 + wrap(i, 8) * 8 + wrap(j - (2 * kLong - k - 1), 8);
        const float edge = std::min({side, 1.0f - side, along, static_cast<float>(kLong) - along});
        const Rgb wood = walnut({along * 10.0f, side * 10.0f}, 40.0f * hash(id));
        return lit(blend(wood, hex(0x8a5a30), 0.35f * hash(id + 200)), (0.72f + 0.42f * hash(id + 100)) * smooth(0.0f, 0.045f, edge));
    });
}

void panelling(Page& c) { // 200 wide, 460 high: paper above, walnut below
    c.ground([](V2 p) {
        const int row = static_cast<int>(std::floor(p.y / 25.0f));
        const float x = p.x + (row % 2 ? 20.0f : 0.0f);
        const V2 q{x - 40.0f * std::floor(x / 40.0f) - 20.0f, p.y - 25.0f * static_cast<float>(row) - 12.5f};
        const float r = std::hypot(q.x, q.y * 0.8f), a = std::atan2(q.x, -q.y);
        const float leaf = r - 9.0f * (0.62f + 0.38f * std::cos(5.0f * a)), stem = std::fabs(r - 11.5f) - 0.5f;
        const float motif = std::clamp(0.5f - std::min(leaf, stem), 0.0f, 1.0f) * (r < 2.2f ? 0.2f : 1.0f);
        return blend(hex(0x14352c), hex(0x2f6350), 0.75f * motif + 0.12f * hash(static_cast<int>(p.x * 5.0f) * 131 + static_cast<int>(p.y * 5.0f)));
    });
    const auto wood = [&](V2 from, V2 to, float seed, float light) {
        c.shaded(from, to, [&](V2 p) { return roundBox(p, {0.5f * (from.x + to.x), 0.5f * (from.y + to.y)}, {0.5f * (to.x - from.x), 0.5f * (to.y - from.y)}, 0.0f); }, [&](V2 p) { return lit(walnut({p.y, p.x * 0.6f}, seed), light); });
    };
    wood({0, 0}, {200, 26}, 1.0f, 0.9f); // Cornice
    c.box({0, 24}, {200, 27}, kBrass, 0.8f);
    wood({0, 318}, {200, 460}, 2.0f, 0.86f);
    c.box({0, 314}, {200, 322}, lit(kWalnut, 1.12f));
    c.box({0, 322}, {200, 325}, kBlack, 0.45f);
    c.box({0, 446}, {200, 460}, kWalnutDark);
    for (const float x : {10.0f, 110.0f}) {
        const V2 from{x, 336}, to{x + 80.0f, 436};
        c.box(from, to, kBlack, 0.55f);
        c.box({from.x + 1.5f, from.y + 1.5f}, {to.x, to.y}, lit(kWalnut, 1.25f), 0.8f);
        wood({from.x + 3.0f, from.y + 3.0f}, {to.x - 3.0f, to.y - 3.0f}, 3.0f + x, 1.08f);
        c.box({from.x + 12.0f, from.y + 12.0f}, {to.x - 12.0f, to.y - 12.0f}, kBlack, 0.35f);
        wood({from.x + 13.0f, from.y + 13.0f}, {to.x - 12.0f, to.y - 12.0f}, 9.0f + x, 1.2f);
    }
}

void rug(Page& c) { // 360 by 540
    static constexpr V2 kHalf{180, 270};
    c.ground([](V2 p) {
        const V2 q{p.x - kHalf.x, p.y - kHalf.y};
        const float edge = std::min(kHalf.x - std::fabs(q.x), kHalf.y - std::fabs(q.y));
        const Rgb red = hex(0x6a1620), navy = hex(0x14203f), cream = hex(0xc9ae7c);
        const auto lattice = [&](float step) { // Small stars in rows
            const float x = p.x / step - std::floor(p.x / step) - 0.5f, y = p.y / step - std::floor(p.y / step) - 0.5f;
            return std::fabs(x) + std::fabs(y) + 0.5f * std::max(std::fabs(x), std::fabs(y));
        };
        Rgb out = red;
        if (edge < 6.0f) out = navy;
        else if (edge < 8.0f) out = cream;
        else if (edge < 34.0f) out = lattice(26.0f) < 0.34f ? (lattice(26.0f) < 0.16f ? red : cream) : navy;
        else if (edge < 36.0f) out = cream;
        else if (edge < 44.0f) out = lattice(9.0f) < 0.4f ? cream : red;
        else {
            const float m = std::fabs(q.x) / 92.0f + std::fabs(q.y) / 150.0f, a = std::atan2(q.y / 150.0f, q.x / 92.0f), petals = m + 0.035f * std::cos(16.0f * a);
            if (petals < 1.0f) out = petals < 0.2f ? cream : petals < 0.42f ? red : petals < 0.46f ? cream : petals < 0.92f ? (lattice(22.0f) < 0.3f ? hex(0xa98040) : navy) : cream;
            else out = lattice(30.0f) < 0.26f ? hex(0xb08a4c) : lattice(30.0f) > 0.98f ? navy : red;
        }
        const float worn = 0.80f + 0.25f * clouds({p.x / 360.0f, p.y / 540.0f}, 6, 3, 3), thread = 0.93f + 0.07f * std::sin(p.y * 4.0f);
        return lit(out, worn * thread);
    });
}

void leather(Page& c) { // 40 by 40, buttoned
    c.ground([](V2 p) {
        const auto button = [&](float bx, float by) {
            const float x = p.x - bx, y = p.y - by;
            return std::hypot(x - 40.0f * std::round(x / 40.0f), y - 40.0f * std::round(y / 40.0f));
        };
        const float near = std::min(button(0, 0), button(20, 20));
        const float u = (p.x + p.y) / 40.0f, v = (p.x - p.y) / 40.0f, fold = std::min(std::fabs(u - std::round(u)), std::fabs(v - std::round(v)));
        const float k = 0.42f + 0.75f * smooth(0.0f, 0.36f, fold) * smooth(0.0f, 9.0f, near);
        return lit(hex(0x6d2417), near < 1.6f ? 1.15f : k + 0.10f * noise(p.x * 1.6f, p.y * 1.6f, 64, 64, 4));
    });
}

void bottle(Page& c, V2 foot, float h, float w, int seed) {
    constexpr std::array<Rgb, 7> kGlass{hex(0xb5651d), hex(0x2f6b3a), hex(0xd99a3a), hex(0xd8e4e6), hex(0x7a2a1c), hex(0x3a5f8f), hex(0xe2c46a)};
    const Rgb glass = kGlass[static_cast<std::size_t>(hash(seed) * 6.99f)];
    const float neck = 0.36f * w, shoulder = h * (0.55f + 0.14f * hash(seed + 5)), y = foot.y;
    const Shape body{{foot.x - w * 0.5f, y}, {foot.x - w * 0.5f, y - shoulder}, {foot.x - neck * 0.5f, y - shoulder - 0.13f * h}, {foot.x - neck * 0.5f, y - h},
                     {foot.x + neck * 0.5f, y - h}, {foot.x + neck * 0.5f, y - shoulder - 0.13f * h}, {foot.x + w * 0.5f, y - shoulder}, {foot.x + w * 0.5f, y}};
    c.shaded({foot.x - w, y - h}, {foot.x + w, y}, [&](V2 p) { return toPolygon(p, body) - 0.3f; }, [&](V2 p) {
        const float across = (p.x - foot.x) / (w * 0.5f);
        return lit(glass, 1.25f - 0.85f * across * across + (std::fabs(across + 0.5f) < 0.14f ? 0.35f : 0.0f));
    }, 0.92f);
    c.box({foot.x - neck * 0.55f, y - h - 0.6f}, {foot.x + neck * 0.55f, y - h * 0.91f}, hash(seed + 9) < 0.5f ? kBrass : hex(0x1b1512));
    if (hash(seed + 3) < 0.8f) c.box({foot.x - w * 0.5f, y - shoulder * 0.78f}, {foot.x + w * 0.5f, y - shoulder * 0.28f}, blend(hex(0xefe3c4), hex(0x8e2f22), hash(seed + 4) < 0.3f ? 0.9f : 0.0f), 0.92f);
}

void bar(Page& c) { // 640 by 300, lit from behind
    c.ground([](V2 p) { return lit(walnut({p.y, p.x * 0.6f}, 5.0f), 0.42f); });
    for (int bay = 0; bay < 3; ++bay) {
        const float x0 = 26.0f + 200.0f * static_cast<float>(bay), x1 = x0 + 188.0f, mid = 0.5f * (x0 + x1);
        const auto arch = [&](V2 p) { return p.y > 74.0f ? roundBox(p, {mid, 190}, {94, 116}, 0.0f) : std::max(ellipse(p, {mid, 74}, {94, 52}), 0.0f) + (ellipse(p, {mid, 74}, {94, 52}) < 0.0f ? -20.0f : 0.0f); };
        c.shape({x0 - 6, 16}, {x1 + 6, 312}, [&](V2 p) { return arch(p) - 5.0f; }, kBrass, 0.75f);
        c.shaded({x0, 20}, {x1, 306}, arch, [&](V2 p) {
            const float shelf = std::fmod(p.y - 14.0f, 72.0f) / 72.0f, side = std::fabs(p.x - mid) / 94.0f;
            return along({{0.0f, hex(0x3a1a08)}, {0.45f, hex(0x9a5216)}, {0.8f, hex(0xe89a38)}, {1.0f, hex(0xffd68a)}}, (0.30f + 0.70f * shelf) * (1.0f - 0.45f * side * side));
        });
        for (int row = 0; row < 3; ++row) {
            const float y = 146.0f + 72.0f * static_cast<float>(row);
            for (int n = 0; n < 14; ++n) {
                const int seed = bay * 400 + row * 40 + n;
                const float x = x0 + 11.0f + 12.7f * static_cast<float>(n);
                if (hash(seed + 77) < 0.9f) bottle(c, {x + 1.5f * (hash(seed + 78) - 0.5f), y}, 36.0f + 17.0f * hash(seed + 79), 8.4f + 2.6f * hash(seed + 80), seed);
            }
            c.box({x0, y}, {x1, y + 4.0f}, hex(0x2a140a));
            c.box({x0, y}, {x1, y + 0.9f}, hex(0xffd890), 0.85f);
        }
    }
    c.box({0, 0}, {640, 14}, lit(kWalnut, 0.6f));
}

void fire(Page& c) { // 200 by 170: a stone surround, embers and flames
    c.ground([](V2 p) { return lit(hex(0x50443a), 0.55f + 0.35f * clouds({p.x / 200.0f, p.y / 170.0f}, 8, 4, 12)); });
    c.box({0, 0}, {200, 14}, lit(kWalnut, 0.75f));
    const auto mouth = [](V2 p) { return roundBox(p, {100, 112}, {62, 62}, 8.0f); };
    c.shape({30, 40}, {170, 175}, [&](V2 p) { return mouth(p) - 5.0f; }, kBrass, 0.6f);
    c.shaded({30, 45}, {170, 175}, mouth, [](V2 p) {
        const float x = (p.x - 100.0f) / 52.0f, up = (166.0f - p.y) / 100.0f;
        const float tongue = 0.72f * (1.0f - x * x) * (0.55f + 0.75f * noise(p.x * 0.10f, 3.0f, 64, 64, 6)) + 0.25f * (noise(p.x * 0.12f, p.y * 0.05f, 64, 64, 7) - 0.5f);
        const float heat = std::clamp((tongue - up) * 2.6f, 0.0f, 1.0f);
        return along({{0.0f, hex(0x160805)}, {0.25f, hex(0x7a1c06)}, {0.55f, hex(0xf0641a)}, {0.85f, hex(0xffc04a)}, {1.0f, hex(0xfff0b8)}}, heat);
    });
    for (int i = 0; i < 4; ++i) c.box({52.0f + 25.0f * static_cast<float>(i), 158.0f - 5.0f * static_cast<float>(i % 2)}, {74.0f + 25.0f * static_cast<float>(i), 168}, hex(0x2a120a));
}

// ------------------------------------------------------------------------------------------- arena
void ball(Page& c, V2 at, float r, Rgb colour, const char* number, bool stripe = false) {
    c.shaded({at.x - r, at.y - r}, {at.x + r, at.y + r}, [&](V2 p) { return std::hypot(p.x - at.x, p.y - at.y) - r; }, [&](V2 p) {
        const float x = (p.x - at.x) / r, y = (p.y - at.y) / r, z = std::sqrt(std::max(0.0f, 1.0f - x * x - y * y));
        const float light = std::clamp(0.30f + 0.85f * (-0.45f * x - 0.62f * y + 0.65f * z), 0.12f, 1.05f);
        const float shine = std::pow(std::max(0.0f, -0.42f * x - 0.60f * y + 0.68f * z), 40.0f);
        return blend(lit(stripe && std::fabs(y) > 0.52f ? hex(0xf4efe2) : colour, light), kWhite, 0.85f * shine);
    });
    if (!number || !*number) return;
    c.disc(at, 0.46f * r, hex(0xf6f2e6));
    const std::string s = number;
    float w = 0.0f;
    letters::textDistance(s, 0.0f, 0.0f, &w);
    const float high = 0.52f * r;
    c.shape({at.x - r, at.y - r}, {at.x + r, at.y + r}, [&](V2 p) { return (letters::textDistance(s, (p.x - at.x) / high + 0.5f * w, 0.5f - (p.y - at.y) / high) - 0.10f) * high; }, hex(0x101014));
}

void word(Page& c, const std::string& s, V2 middle, float high, float half, Rgb colour, float alpha = 1.0f) {
    float w = 0.0f;
    letters::textDistance(s, 0.0f, 0.0f, &w);
    c.shape({middle.x - 0.5f * w * high - high, middle.y - high}, {middle.x + 0.5f * w * high + high, middle.y + high},
            [&](V2 p) { return (letters::textDistance(s, (p.x - middle.x) / high + 0.5f * w, 0.5f - (p.y - middle.y) / high) - half) * high; }, colour, alpha);
}

void screen(Page& c) { // 1100 by 330, the wall behind the final
    c.ground([](V2 p) {
        const V2 q{p.x - 550.0f, p.y - 170.0f};
        const float a = std::atan2(q.y, q.x), r = std::hypot(q.x, q.y);
        const float ray = smooth(0.25f, 0.95f, 0.5f + 0.5f * std::sin(a * 18.0f + 0.5f * std::sin(a * 7.0f)));
        const Rgb deep = along({{0.0f, hex(0x2f7bff)}, {0.28f, hex(0x1746c4)}, {0.62f, hex(0x0b1f66)}, {1.0f, hex(0x050a26)}}, r / 560.0f);
        return blend(deep, hex(0x5fd0ff), 0.34f * ray * smooth(560.0f, 120.0f, r));
    });
    for (int side = -1; side <= 1; side += 2) { // Slanted bars in ball colours at the ends
        constexpr std::array<Rgb, 4> kBars{hex(0xffc21a), hex(0xe0202c), hex(0x0f9a55), hex(0xff7a18)};
        for (std::size_t i = 0; i < kBars.size(); ++i) {
            const float s = static_cast<float>(side), x = 550.0f + s * (525.0f - 24.0f * static_cast<float>(i)), lean = 34.0f;
            c.polygon({{x - 9.0f, 330}, {x + 9.0f, 330}, {x + 9.0f + lean, 0}, {x - 9.0f + lean, 0}}, kBars[i], 0.92f);
        }
    }
    c.disc({550, 165}, 142.0f, hex(0x9fe6ff), 0.35f);
    c.disc({550, 165}, 134.0f, hex(0x0a1236));
    ball(c, {550, 165}, 126.0f, hex(0x18181c), "8");
    word(c, "BLACK", {268, 166}, 84.0f, 0.088f, kWhite);
    word(c, "EIGHT", {832, 166}, 84.0f, 0.088f, kWhite);
    c.box({150, 236}, {392, 241}, hex(0xffc21a));
    c.box({722, 236}, {962, 241}, hex(0xffc21a));
    c.ground([&c](V2 p) { // Made of dots
        const int x = std::clamp(static_cast<int>(p.x / 1100.0f * static_cast<float>(c.pic.w)), 0, c.pic.w - 1), y = std::clamp(static_cast<int>(p.y / 330.0f * static_cast<float>(c.pic.h)), 0, c.pic.h - 1);
        const uint8_t* o = &c.pic.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(c.pic.w) + static_cast<std::size_t>(x)) * 4];
        const float dx = std::fmod(p.x, 100.0f), dy = std::fmod(p.y, 110.0f); // The seams between its cabinets
        return lit({o[0], o[1], o[2]}, dx < 0.6f || dy < 0.6f ? 0.72f : 1.0f);
    });
}

void crowd(Page& c) { // 400 by 110: one row, seen from the table
    c.ground([](V2 p) { return along({{0.0f, hex(0x04060f)}, {1.0f, hex(0x0b1024)}}, p.y / 110.0f); });
    for (int row = 0; row < 2; ++row)
        for (int n = -1; n < 9; ++n) {
            const int seed = wrap(n, 8) + 50 * row;
            if (hash(seed + 900) > 0.93f) continue;
            const float x = 25.0f + 50.0f * static_cast<float>(n) + (row ? 25.0f : 0.0f) + 7.0f * (hash(seed + 300) - 0.5f), y = 44.0f + 16.0f * static_cast<float>(row) - 9.0f * hash(seed + 301);
            const Rgb cloth = blend(hex(0x10162c), hex(0x2b3355), hash(seed + 302)), skin = blend(hex(0x2c2430), hex(0x5a4a55), hash(seed + 303));
            const auto body = [&](V2 p) { return ellipse(p, {x, y + 48.0f}, {21.0f, 34.0f}); };
            const auto head = [&](V2 p) { return ellipse(p, {x, y}, {8.6f, 11.0f}); };
            c.shape({x - 24, y - 20}, {x + 24, 112}, [&](V2 p) { return std::min(body(p), head(p)) - 1.0f; }, hex(0x3b63c8), 0.55f); // Light from behind
            c.shaded({x - 24, y}, {x + 24, 112}, body, [&](V2 p) { return lit(cloth, 1.0f - 0.5f * smooth(y + 20.0f, 108.0f, p.y)); });
            c.shape({x - 12, y - 14}, {x + 12, y + 14}, head, skin);
            c.shape({x - 12, y - 14}, {x + 12, y + 2}, [&](V2 p) { return std::max(ellipse(p, {x, y - 1.5f}, {9.4f, 11.4f}), p.y - y + 3.0f); }, blend(hex(0x0a0910), hex(0x2a1c18), hash(seed + 304))); // Hair
        }
    c.box({0, 106}, {400, 110}, hex(0x02030a));
}

void ribbon(Page& c) { // 160 by 34, along the front of the stands
    constexpr std::array<Rgb, 4> kBalls{hex(0xffc21a), hex(0x2f7bff), hex(0xe0202c), hex(0x0f9a55)};
    c.ground([](V2 p) { return blend(hex(0x0a2a9a), hex(0x2f7bff), 0.5f + 0.5f * std::sin(p.x / 160.0f * 2.0f * kPi)); });
    c.box({0, 0}, {160, 2}, hex(0x9fe6ff));
    c.box({0, 32}, {160, 34}, hex(0x9fe6ff));
    for (std::size_t i = 0; i < kBalls.size(); ++i) {
        const float x = 20.0f + 40.0f * static_cast<float>(i);
        c.disc({x, 17}, 9.0f, kWhite);
        c.disc({x, 17}, 7.6f, kBalls[i]);
    }
}

void beam(Page& c) { // 100 by 400: from a point at the top, fading as it falls
    for (int y = 0; y < c.pic.h; ++y)
        for (int x = 0; x < c.pic.w; ++x) {
            const float down = (static_cast<float>(y) + 0.5f) / static_cast<float>(c.pic.h), off = std::fabs((static_cast<float>(x) + 0.5f) / static_cast<float>(c.pic.w) - 0.5f) * 2.0f;
            const float half = 0.10f + 0.80f * down, in = 1.0f - smooth(0.35f * half, half, off);
            uint8_t* o = &c.pic.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(c.pic.w) + static_cast<std::size_t>(x)) * 4];
            o[0] = 190, o[1] = 215, o[2] = 255;
            o[3] = static_cast<uint8_t>(std::lround(255.0f * 0.30f * in * std::pow(1.0f - down, 1.6f)));
        }
}

// ------------------------------------------------------------------------------------------- loft
void brick(Page& c) { // 100 by 60: bricks of 25 by 7.5
    c.ground([](V2 p) {
        const int row = static_cast<int>(p.y / 7.5f);
        const float x = p.x + (row % 2 ? 12.5f : 0.0f);
        const int col = wrap(static_cast<int>(std::floor(x / 25.0f)), 4), id = row * 7 + col;
        const float fx = x - 25.0f * std::floor(x / 25.0f), fy = p.y - 7.5f * static_cast<float>(row);
        const float n = clouds({p.x / 100.0f, p.y / 60.0f}, 16, 3, 21), edge = std::min({fx, 25.0f - fx, fy, 7.5f - fy}) + 0.7f * (n - 0.5f);
        const Rgb clay = blend(blend(hex(0x6e3226), hex(0x8f4a34), hash(id + 60)), hex(0x3c1e1a), hash(id + 90) > 0.8f ? 0.55f : 0.0f);
        return blend(lit(hex(0x57504c), 0.55f + 0.5f * n), lit(clay, 0.62f + 0.62f * n), smooth(0.35f, 0.95f, edge));
    });
}

void concrete(Page& c) { // 300 by 300, polished, cut into slabs
    c.ground([](V2 p) {
        const V2 s{p.x / 300.0f, p.y / 300.0f};
        const float n = 0.7f * clouds(s, 4, 5, 31) + 0.3f * clouds(s, 40, 2, 37);
        const float joint = std::min(std::min(std::fmod(p.x, 150.0f), 150.0f - std::fmod(p.x, 150.0f)), std::min(std::fmod(p.y, 150.0f), 150.0f - std::fmod(p.y, 150.0f)));
        return lit(blend(hex(0x34343c), hex(0x6a6a74), n), 0.45f + 0.55f * smooth(0.3f, 1.1f, joint));
    });
}

void skyline(Page& c) { // 1200 by 330: an invented city at night, over the water
    constexpr float kShore = 262.0f;
    const auto sky = [](V2 p) { return along({{0.0f, hex(0x070a24)}, {0.45f, hex(0x1c1650)}, {0.75f, hex(0x5a2470)}, {0.95f, hex(0xc0507a)}, {1.0f, hex(0xffa070)}}, p.y / kShore); };
    c.ground(sky);
    for (int i = 0; i < 90; ++i) c.disc({1200.0f * hash(i + 1000), 130.0f * hash(i + 1100)}, 0.5f + 0.7f * hash(i + 1200), kWhite, 0.75f);
    c.disc({905, 62}, 26.0f, hex(0xfff0d0), 0.25f);
    c.disc({905, 62}, 20.0f, hex(0xfff3da));
    constexpr std::array<Rgb, 3> kFar{hex(0x4a2a72), hex(0x271a52), hex(0x0f0f2c)};
    for (int layer = 0; layer < 3; ++layer) {
        float x = -20.0f;
        for (int n = 0; x < 1200.0f; ++n) {
            const int seed = layer * 500 + n;
            const float w = 26.0f + 34.0f * hash(seed + 2000), middle = 1.0f - std::fabs(x - 560.0f) / 760.0f;
            const float h = (52.0f + 40.0f * static_cast<float>(2 - layer)) * (0.55f + 0.7f * hash(seed + 2100)) * (0.6f + 0.7f * middle);
            const float top = kShore - h;
            c.box({x, top}, {x + w, kShore}, kFar[static_cast<std::size_t>(layer)]);
            if (hash(seed + 2200) > 0.72f) c.polygon({{x + 0.3f * w, top}, {x + 0.7f * w, top}, {x + 0.5f * w, top - 20.0f}}, kFar[static_cast<std::size_t>(layer)]);
            if (hash(seed + 2300) > 0.8f) c.disc({x + 0.5f * w, top - 20.0f}, 1.3f, hex(0xff4040));
            for (float wy = top + 5.0f; wy < kShore - 4.0f; wy += 6.5f)
                for (float wx = x + 3.0f; wx < x + w - 4.0f; wx += 5.5f) {
                    const float dice = hash(static_cast<int>(wx * 13.0f) + static_cast<int>(wy * 977.0f) + seed * 3);
                    if (dice < 0.20f + 0.10f * static_cast<float>(layer)) c.box({wx, wy}, {wx + 2.6f, wy + 3.3f}, dice < 0.05f ? hex(0x8fe0ff) : hex(0xffcf7a), 0.45f + 0.25f * static_cast<float>(layer));
                }
            x += w + 3.0f * hash(seed + 2400);
        }
    }
    const Picture above = c.pic; // The water has it upside down, broken by the waves
    c.shaded({0, kShore}, {1200, 330}, [](V2 p) { return kShore - p.y; }, [&](V2 p) {
        const float deep = (p.y - kShore) / (330.0f - kShore), wave = 9.0f * deep * (noise(p.x * 0.05f, p.y * 0.9f, 4096, 4096, 41) - 0.5f);
        const float x = std::clamp(p.x + wave, 0.0f, 1199.0f), y = kShore - 2.0f - 2.2f * (p.y - kShore);
        const auto col = static_cast<std::size_t>(x / 1200.0f * static_cast<float>(above.w)), row = static_cast<std::size_t>(std::max(0.0f, y) / 330.0f * static_cast<float>(above.h));
        const uint8_t* o = &above.rgba[(row * static_cast<std::size_t>(above.w) + col) * 4];
        return lit({o[0], o[1], o[2]}, 0.62f - 0.25f * deep);
    });
}

// A tube of light by the distance to its middle: white inside, its colour round it, and the glow it throws.
template <class Distance> void neon(Page& c, float unit, float tube, Rgb colour, Distance distance) {
    for (int y = 0; y < c.pic.h; ++y)
        for (int x = 0; x < c.pic.w; ++x) {
            const float d = distance(V2{(static_cast<float>(x) + 0.5f) * unit, (static_cast<float>(y) + 0.5f) * unit});
            const float core = 1.0f - smooth(0.25f * tube, 0.75f * tube, d), body = 1.0f - smooth(tube - unit, tube + unit, d), halo = 0.50f * std::exp(-std::max(0.0f, d - tube) / (5.0f * tube));
            const float a = std::max(body, halo);
            uint8_t* o = &c.pic.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(c.pic.w) + static_cast<std::size_t>(x)) * 4];
            const float was = static_cast<float>(o[3]) / 255.0f, sum = a + was * (1.0f - a);
            const Rgb now = blend(colour, kWhite, 0.85f * core);
            const auto over = [&](uint8_t from, uint8_t to) { return static_cast<uint8_t>(std::lround(sum <= 0.0f ? 0.0f : (static_cast<float>(to) * a + static_cast<float>(from) * was * (1.0f - a)) / sum)); };
            o[0] = over(o[0], now.r), o[1] = over(o[1], now.g), o[2] = over(o[2], now.b);
            o[3] = static_cast<uint8_t>(std::lround(255.0f * std::min(1.0f, sum)));
        }
}
constexpr Rgb kPink = hex(0xff2f86), kCyan = hex(0x25d6ff), kAmber = hex(0xffb03a);

float fade(V2 p, V2 all, float margin) { return smooth(0.0f, margin, std::min({p.x, all.x - p.x, p.y, all.y - p.y})); }

void clearEdges(Page& c, float unit, V2 all, float margin) { // So that the glow never ends in a line
    for (int y = 0; y < c.pic.h; ++y)
        for (int x = 0; x < c.pic.w; ++x) {
            uint8_t& a = c.pic.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(c.pic.w) + static_cast<std::size_t>(x)) * 4 + 3];
            a = static_cast<uint8_t>(static_cast<float>(a) * fade({(static_cast<float>(x) + 0.5f) * unit, (static_cast<float>(y) + 0.5f) * unit}, all, margin));
        }
}

void neonEight(Page& c, float unit) { // 220 by 220
    neon(c, unit, 2.2f, kPink, [](V2 p) { return std::fabs(std::hypot(p.x - 110.0f, p.y - 110.0f) - 78.0f); });
    neon(c, unit, 2.2f, kCyan, [](V2 p) { return std::min(std::fabs(std::hypot(p.x - 110.0f, p.y - 84.0f) - 20.0f), std::fabs(std::hypot(p.x - 110.0f, p.y - 131.0f) - 26.0f)); });
    clearEdges(c, unit, {220, 220}, 22.0f);
}

void neonShot(Page& c, float unit) { // 320 by 170: a cue, a ball, and where it goes
    neon(c, unit, 2.0f, kAmber, [](V2 p) { return std::min({toSegment(p, {26, 134}, {150, 95}), toSegment(p, {26, 143}, {150, 97}), toSegment(p, {26, 134}, {26, 143})}); });
    neon(c, unit, 2.0f, kCyan, [](V2 p) { return std::fabs(std::hypot(p.x - 184.0f, p.y - 84.0f) - 24.0f); });
    neon(c, unit, 2.0f, kPink, [](V2 p) {
        float d = 1e9f;
        for (int i = 0; i < 3; ++i) {
            const float x = 226.0f + 22.0f * static_cast<float>(i), y = 70.0f - 7.0f * static_cast<float>(i);
            d = std::min({d, toSegment(p, {x, y - 11.0f}, {x + 11.0f, y - 3.0f}), toSegment(p, {x + 11.0f, y - 3.0f}, {x + 3.0f, y + 11.0f})});
        }
        return d;
    });
    clearEdges(c, unit, {320, 170}, 20.0f);
}

void neonName(Page& c, float unit) { // 460 by 130
    const std::string name = "BLACK EIGHT";
    float w = 0.0f;
    letters::textDistance(name, 0.0f, 0.0f, &w);
    const float high = 380.0f / w;
    neon(c, unit, 2.1f, kPink, [&](V2 p) { return letters::textDistance(name, (p.x - 40.0f) / high, 0.5f - (p.y - 58.0f) / high) * high; });
    neon(c, unit, 1.8f, kCyan, [](V2 p) { return toSegment(p, {60, 104}, {400, 104}); });
    clearEdges(c, unit, {460, 130}, 20.0f);
}

// ------------------------------------------------------------------------------------------- studio
void columns(Page& c) { // 1500 by 460, as on the home screen
    c.ground([](V2 p) { return p.x < 700.0f ? hex(0x1f4fd6) : p.x < 1100.0f ? hex(0xffa51a) : hex(0x0f7a45); });
    const auto inside = [&](float from, float to, auto draw) { // Only within its column
        const Picture was = c.pic;
        draw();
        for (int y = 0; y < c.pic.h; ++y)
            for (int x = 0; x < c.pic.w; ++x) {
                const float at = (static_cast<float>(x) + 0.5f) * 1500.0f / static_cast<float>(c.pic.w);
                if (at >= from && at < to) continue;
                const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(c.pic.w) + static_cast<std::size_t>(x)) * 4;
                std::copy_n(was.rgba.begin() + static_cast<std::ptrdiff_t>(i), 4, c.pic.rgba.begin() + static_cast<std::ptrdiff_t>(i));
            }
    };
    inside(0, 700, [&] {
        c.disc({520, 190}, 198.0f, hex(0x4a78ee));
        c.disc({520, 190}, 190.0f, hex(0x15151a));
        c.disc({520, 190}, 92.0f, hex(0xf8f5ea));
        word(c, "8", {520, 190}, 118.0f, 0.12f, hex(0x15151a));
    });
    inside(700, 1100, [&] {
        c.disc({900, 190}, 190.0f, hex(0xf2eee0));
        c.shape({700, 90}, {1100, 290}, [](V2 p) { return std::max(std::hypot(p.x - 900.0f, p.y - 190.0f) - 190.0f, std::fabs(p.y - 190.0f) - 96.0f); }, hex(0xf2b91d));
        c.disc({900, 190}, 92.0f, hex(0xf8f5ea));
        word(c, "9", {900, 190}, 118.0f, 0.12f, hex(0x15151a));
    });
    inside(1100, 1500, [&] {
        c.disc({1300, 190}, 190.0f, hex(0xc81e28));
        c.disc({1240, 110}, 34.0f, hex(0xe88a8a));
    });
}

} // namespace

Size sizeOf(Art art) {
    constexpr Size kCanvas{104.0f * card::kWide / card::kHigh, 104.0f}; // Of a card
    constexpr std::array<Size, kArts> kSizes{{{80, 80}, {200, 460}, {360, 540}, {40, 40}, {640, 300}, {200, 170}, {1100, 330}, {400, 110}, {160, 34}, {100, 400},
                                              {100, 60}, {300, 300}, {1200, 330}, {220, 220}, {320, 170}, {460, 130}, {1500, 460},
                                              kCanvas, kCanvas, kCanvas, kCanvas, kCanvas, kCanvas}};
    return kSizes[static_cast<std::size_t>(art)];
}

bool repeats(Art art) {
    switch (art) {
        case Art::Herringbone: case Art::Panelling: case Art::Leather: case Art::Crowd: case Art::Ribbon: case Art::Brick: case Art::Concrete: return true;
        default: return false;
    }
}

bool clear(Art art) { return art == Art::Beam || art == Art::NeonEight || art == Art::NeonShot || art == Art::NeonName; }

int widthOf(Art art) {
    constexpr std::array<int, kArts> kWidths{1024, 512, 1024, 256, 2048, 512, 2048, 1024, 256, 128, 512, 1024, 2048, 512, 640, 1024, 2048, 512, 512, 512, 512, 512, 512};
    return kWidths[static_cast<std::size_t>(art)];
}

std::span<const Art> artOf(Room room) {
    static constexpr Art kClub[] = {Art::Herringbone, Art::Panelling, Art::Rug, Art::Leather, Art::Bar, Art::Fire,
                                    Art::CanvasInk, Art::CanvasKoi, Art::CanvasRack, Art::CanvasBlossom, Art::CanvasSky, Art::CanvasThunder};
    static constexpr Art kArena[] = {Art::Screen, Art::Crowd, Art::Ribbon, Art::Beam};
    static constexpr Art kLoft[] = {Art::Brick, Art::Concrete, Art::Skyline, Art::NeonEight, Art::NeonShot, Art::NeonName};
    static constexpr Art kStudio[] = {Art::Columns};
    switch (room) {
        case Room::Club: return kClub;
        case Room::Arena: return kArena;
        case Room::Loft: return kLoft;
        case Room::Studio: return kStudio;
        case Room::Plain: break;
    }
    return {};
}

Picture paint(Art art, int width) {
    const auto canvas = [width](std::string_view ground) { return card::paintBackground(card::itemIndex(card::Part::Background, ground), width); };
    switch (art) {
        case Art::CanvasInk: return canvas("ink");
        case Art::CanvasKoi: return canvas("koi");
        case Art::CanvasRack: return canvas("rack");
        case Art::CanvasBlossom: return canvas("blossom");
        case Art::CanvasSky: return canvas("sky");
        case Art::CanvasThunder: return canvas("thunder");
        default: break;
    }
    const Size size = sizeOf(art);
    Page c(width, std::max(1, static_cast<int>(static_cast<float>(width) * size.high / size.wide + 0.5f)), size.wide);
    const float unit = size.wide / static_cast<float>(width);
    switch (art) {
        case Art::Herringbone: herringbone(c); break;
        case Art::Panelling: panelling(c); break;
        case Art::Rug: rug(c); break;
        case Art::Leather: leather(c); break;
        case Art::Bar: bar(c); break;
        case Art::Fire: fire(c); break;
        case Art::Screen: screen(c); break;
        case Art::Crowd: crowd(c); break;
        case Art::Ribbon: ribbon(c); break;
        case Art::Beam: beam(c); break;
        case Art::Brick: brick(c); break;
        case Art::Concrete: concrete(c); break;
        case Art::Skyline: skyline(c); break;
        case Art::NeonEight: neonEight(c, unit); break;
        case Art::NeonShot: neonShot(c, unit); break;
        case Art::NeonName: neonName(c, unit); break;
        case Art::Columns: columns(c); break;
        default: break;
    }
    return std::move(c.pic);
}

} // namespace snooker::rooms
