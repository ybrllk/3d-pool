// What stands about in the rooms, the shadows under it and the light on the walls round it. All of it keeps clear of the
// table: nothing within 3.2 m of its middle to the sides or 4.2 m to the ends, where the players walk and the camera goes.
#include "app/renderer/room_builder.hpp"

#include <algorithm>

namespace snooker::renderer {

namespace {

const Surface kIvory{{238, 232, 214, 255}, 0.22f, 0.0f};
const Surface kGold{{232, 184, 84, 255}, 0.22f, 1.0f};

// A thing built round its own middle, then turned and put somewhere.
struct Spot {
    float x, z, yaw;
    Vector3 at(float lx, float y, float lz) const { return {x + lx * std::cos(yaw) + lz * std::sin(yaw), y, z - lx * std::sin(yaw) + lz * std::cos(yaw)}; }
};

Surface ballColour(int n) { // As in the set
    constexpr std::array<Color, 8> k{{{246, 190, 28, 255}, {28, 74, 200, 255}, {206, 28, 38, 255}, {92, 40, 150, 255}, {240, 122, 22, 255}, {14, 118, 64, 255}, {128, 24, 32, 255}, {20, 20, 24, 255}}};
    return {k[static_cast<std::size_t>((n - 1) % 8)], 0.14f, 0.0f};
}

} // namespace

void ClubScene::Builder::wash(const Wall& w, float u, float y, float halfWide, float halfHigh, Vector3 colour) {
    MeshBuilder mb;
    // Never past the floor or the ceiling: the picture is cut there instead
    const float lo = std::max(y - halfHigh, 0.02f), hi = std::min(y + halfHigh, kH - 0.02f);
    const auto v = [&](float at) { return 0.5f - 0.5f * (at - y) / halfHigh; };
    w.sheet(mb, u - halfWide, u + halfWide, lo, hi, 0.028f, kShine, {0, v(lo)}, {1, v(hi)});
    pools.push_back({std::move(mb), colour});
}

void ClubScene::Builder::washFloor(float x, float z, float halfX, float halfZ, Vector3 colour, float up) {
    MeshBuilder mb;
    mb.quad({x - halfX, y0 + up, z + halfZ}, {x + halfX, y0 + up, z + halfZ}, {x + halfX, y0 + up, z - halfZ}, {x - halfX, y0 + up, z - halfZ}, {0, 1}, {1, 0}, kShine);
    pools.push_back({std::move(mb), colour});
}

void ClubScene::Builder::ball(MeshBuilder& mb, Vector3 at, float r, const Surface& s, float from, float to) const {
    std::vector<Vector2> profile;
    const int steps = std::max(3, static_cast<int>((quality >= 2 ? 16.0f : 8.0f) * (to - from) * 0.5f));
    const float a0 = std::asin(from), a1 = std::asin(to);
    for (int i = 0; i <= steps; ++i) {
        const float a = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(steps);
        profile.push_back({std::max(0.0f, r * std::cos(a)), r * std::sin(a)});
    }
    mb.lathe(at, profile, 32, s);
}

void ClubScene::Builder::armchair(float x, float z, float yaw, const Surface& cover, const Surface& wood) {
    const Spot p{x, z, yaw}; // Looking along +z of its own
    things.box(p.at(0.0f, y0 + 0.30f, 0.03f), {0.31f, 0.13f, 0.34f}, cover, yaw);
    things.box(p.at(0.0f, y0 + 0.64f, -0.31f), {0.36f, 0.32f, 0.09f}, cover, yaw);
    for (const float s : {-1.0f, 1.0f}) {
        things.box(p.at(s * 0.37f, y0 + 0.36f, 0.0f), {0.075f, 0.20f, 0.36f}, cover, yaw);
        things.tube({p.at(s * 0.37f, y0 + 0.57f, -0.36f), p.at(s * 0.37f, y0 + 0.57f, 0.36f)}, 0.085f, 12, cover);
        for (const float e : {-0.28f, 0.30f}) things.tube({p.at(s * 0.34f, y0, e), p.at(s * 0.34f, y0 + 0.18f, e)}, 0.022f, 8, wood);
    }
    things.tube({p.at(-0.36f, y0 + 0.96f, -0.31f), p.at(0.36f, y0 + 0.96f, -0.31f)}, 0.09f, 12, cover);
    shadow(x, z, 0.40f, 0.40f);
}

void ClubScene::Builder::chair(float x, float z, float yaw, const Surface& cover) {
    const Spot p{x, z, yaw};
    things.box(p.at(0.0f, y0 + 0.47f, 0.0f), {0.23f, 0.035f, 0.23f}, cover, yaw);
    things.box(p.at(0.0f, y0 + 0.78f, -0.23f), {0.22f, 0.17f, 0.025f}, cover, yaw);
    for (const float s : {-1.0f, 1.0f}) {
        things.tube({p.at(s * 0.21f, y0, -0.25f), p.at(s * 0.21f, y0 + 0.92f, -0.245f)}, 0.013f, 8, kChrome);
        things.tube({p.at(s * 0.21f, y0, 0.22f), p.at(s * 0.21f, y0 + 0.46f, 0.21f)}, 0.013f, 8, kChrome);
    }
    shadow(x, z, 0.24f, 0.24f, 0.2f, 0.5f);
}

void ClubScene::Builder::roundTable(float x, float z, float high, float r, const Surface& top, const Surface& foot) {
    pillar(x, z, 0.0f, {{0.0f, 0.02f}, {0.6f * r, 0.018f}, {0.6f * r, 0.03f}, {0.05f, 0.06f}, {0.028f, 0.12f}, {0.028f, high - 0.06f}, {0.08f, high - 0.03f}}, foot, 20);
    pillar(x, z, high - 0.03f, {{0.0f, 0.0f}, {r - 0.01f, 0.0f}, {r, 0.008f}, {r, 0.026f}, {r - 0.008f, 0.03f}, {0.0f, 0.03f}}, top, 32);
    shadow(x, z, r, r, 0.25f, 0.5f, true);
}

void ClubScene::Builder::glass(float x, float up, float z, const Surface& drink) {
    pillar(x, z, up, {{0.0f, 0.004f}, {0.030f, 0.004f}, {0.036f, 0.085f}, {0.0f, 0.085f}}, drink, 14);
    pillar(x, z, up, {{0.033f, 0.0f}, {0.040f, 0.125f}, {0.037f, 0.125f}}, {{196, 206, 214, 255}, 0.10f, 0.0f}, 14);
}

void ClubScene::Builder::plant(float x, float z, float high, const Surface& pot) {
    pillar(x, z, 0.0f, {{0.0f, 0.0f}, {0.15f, 0.0f}, {0.21f, 0.34f}, {0.22f, 0.36f}, {0.19f, 0.36f}, {0.18f, 0.32f}, {0.0f, 0.32f}}, pot, 24);
    const int leaves = quality >= 2 ? 26 : 14;
    for (int i = 0; i < leaves; ++i) { // Long leaves that hang over at the end
        const auto k = static_cast<float>(i);
        const float turn = 2.39996f * k, t = k / static_cast<float>(leaves), reach = 0.20f + 0.34f * std::fmod(k * 0.618f, 1.0f), tall = high * (0.55f + 0.45f * (1.0f - t)), wide = 0.045f + 0.02f * std::fmod(k * 0.37f, 1.0f);
        const Vector3 out{std::cos(turn), 0.0f, std::sin(turn)}, side{-out.z, 0.0f, out.x};
        const auto shade = static_cast<unsigned char>(78 + (i * 29) % 50);
        const Surface leaf{{static_cast<unsigned char>(shade / 3), shade, static_cast<unsigned char>(shade / 2), 255}, 0.5f, 0.0f};
        constexpr int kSteps = 4;
        const auto point = [&](int n, float s) {
            const float a = static_cast<float>(n) / kSteps, across = wide * std::sin(PI * std::min(1.0f, 0.18f + 0.82f * a)) * s;
            const float along = 0.04f + reach * a * a, up = y0 + 0.32f + (tall - 0.32f) * (1.55f * a - 0.55f * a * a * a);
            return Vector3{x + out.x * along + side.x * across, up, z + out.z * along + side.z * across};
        };
        for (int n = 0; n < kSteps; ++n) things.quad(point(n, -1.0f), point(n, 1.0f), point(n + 1, 1.0f), point(n + 1, -1.0f), leaf);
    }
    shadow(x, z, 0.30f, 0.30f, 0.35f, 0.55f, true);
}

void ClubScene::Builder::cueRack(const Wall& w, float u, const Surface& wood) {
    w.block(things, u - 0.52f, u + 0.52f, 0.55f, 0.66f, 0.0f, 0.13f, wood);
    w.block(things, u - 0.52f, u + 0.52f, 1.52f, 1.62f, 0.0f, 0.10f, wood);
    for (const float e : {-0.52f, 0.46f}) w.block(things, u + e, u + e + 0.06f, 0.5f, 2.15f, 0.0f, 0.07f, wood);
    w.block(things, u - 0.55f, u + 0.55f, 2.12f, 2.19f, 0.0f, 0.12f, wood);
    constexpr std::array<Color, 4> kButts{{{28, 24, 26, 255}, {104, 34, 26, 255}, {60, 34, 20, 255}, {22, 44, 78, 255}}};
    for (int i = 0; i < 6; ++i) {
        const Vector3 at = w.at(u - 0.36f + 0.144f * static_cast<float>(i), 0.66f, 0.075f);
        const Surface butt{kButts[static_cast<std::size_t>(i % 4)], 0.24f, 0.0f}, shaft{{226, 196, 148, 255}, 0.35f, 0.0f};
        things.lathe(at, {{0.0f, 0.0f}, {0.0145f, 0.0f}, {0.0110f, 0.72f}}, 12, butt);
        things.lathe(at, {{0.0112f, 0.72f}, {0.0112f, 0.735f}}, 12, kBrass);
        things.lathe(at, {{0.0110f, 0.735f}, {0.0063f, 1.42f}, {0.0f, 1.422f}}, 12, shaft);
    }
}

void ClubScene::Builder::otherTable(float x, float z, const Surface& wood, Vector3 cloth, Vector3 lamp, bool hanging) {
    constexpr float hx = 0.635f, hz = 1.27f, rail = 0.14f, top = 0.83f;
    for (const float s : {-1.0f, 1.0f}) {
        things.box({x + s * (hx + 0.5f * rail), y0 + top - 0.02f, z}, {0.5f * rail, 0.045f, hz + rail}, wood);
        things.box({x, y0 + top - 0.02f, z + s * (hz + 0.5f * rail)}, {hx, 0.045f, 0.5f * rail}, wood);
        for (const float t : {-1.0f, 1.0f}) {
            pillar(x + s * (hx - 0.05f), z + t * (hz - 0.12f), 0.0f, {{0.0f, 0.0f}, {0.055f, 0.0f}, {0.07f, 0.06f}, {0.05f, 0.12f}, {0.075f, 0.34f}, {0.075f, 0.56f}}, wood, 16);
            for (const float at : {t, 0.0f}) things.lathe({x + s * (hx + 0.012f), y0 + top + 0.027f, z + at * (hz + (at == 0.0f ? 0.0f : 0.012f))}, {{0.0f, 0.0f}, {0.062f, 0.0f}}, 18, {{8, 8, 8, 255}, 0.9f, 0.0f});
        }
    }
    things.box({x, y0 + 0.66f, z}, {hx + 0.10f, 0.11f, hz + 0.10f}, wood);
    // The cloth in the light of its own lamp: painted, since the shader's light is over the match table
    MeshBuilder slate;
    slate.quad({x - hx, y0 + top, z + hz}, {x + hx, y0 + top, z + hz}, {x + hx, y0 + top, z - hz}, {x - hx, y0 + top, z - hz}, kShine);
    add(slate, {}, 1.0f, false, false, Vector3Scale(cloth, hanging ? 0.42f : 0.16f));
    MeshBuilder noses;
    for (const float s : {-1.0f, 1.0f}) {
        noses.box({x + s * (hx - 0.022f), y0 + top + 0.018f, z}, {0.022f, 0.018f, hz - 0.08f}, kShine);
        noses.box({x, y0 + top + 0.018f, z + s * (hz - 0.022f)}, {hx - 0.08f, 0.018f, 0.022f}, kShine);
    }
    add(noses, {}, 1.0f, false, false, Vector3Scale(cloth, hanging ? 0.75f : 0.24f));
    constexpr float r = 0.028f;
    constexpr std::array<std::array<float, 2>, 9> kLeft{{{0.10f, -0.62f}, {-0.31f, -0.95f}, {0.42f, -0.21f}, {-0.05f, 0.33f}, {-0.44f, 0.12f}, {0.28f, 0.71f}, {0.02f, -1.02f}, {-0.22f, 0.84f}, {0.36f, -0.88f}}};
    for (std::size_t i = 0; i < kLeft.size(); ++i) ball(things, {x + kLeft[i][0], y0 + top + r, z + kLeft[i][1]}, r, i == 0 ? kIvory : ballColour(static_cast<int>(i)));
    shadow(x, z, hx + 0.10f, hz + 0.10f, 0.40f, 0.72f);
    if (!hanging) return;
    MeshBuilder shade, inside;
    for (const float dz : {-0.55f, 0.55f}) {
        const Vector3 at{x, y0 + 1.98f, z + dz};
        shade.lathe(at, {{0.24f, 0.0f}, {0.19f, 0.11f}, {0.07f, 0.17f}, {0.012f, 0.20f}, {0.010f, kH - 1.98f}}, 28, {{14, 60, 40, 255}, 0.25f, 0.0f});
        inside.lathe(at, {{0.0f, 0.03f}, {0.225f, 0.01f}}, 28, kShine);
    }
    add(shade, {}, 0.0f, true);
    add(inside, {}, 1.0f, true, false, lamp);
    washFloor(x, z, 2.1f, 2.7f, Vector3Scale(lamp, 0.05f));
}

void ClubScene::Builder::furnish(float floorUp) {
    if (!feet.empty()) {
        MeshBuilder ground;
        ground.quad({-kW, y0 + floorUp, kL}, {kW, y0 + floorUp, kL}, {kW, y0 + floorUp, -kL}, {-kW, y0 + floorUp, -kL}, {0, 1}, {1, 0}, kShine);
        add(ground, picture(rooms::shadeOf(feet, kW, kL, quality >= 1 ? 512 : 256), false), 1e-4f, false, true);
    }
    add(things);
    if (!things.empty()) std::rotate(scene.parts_.begin(), scene.parts_.end() - 1, scene.parts_.end()); // First: the walls and the floor behind it need no work then
    for (Pool& p : pools) add(p.mesh, picture(rooms::softSpot(64), false), 1.0f, false, true, p.colour);
    // What is seen through comes after everything solid
    std::stable_partition(scene.parts_.begin(), scene.parts_.end(), [](const Part& p) { return !p.clear; });
}

// ------------------------------------------------------------------------------------------- plain
void ClubScene::Builder::furnishPlain() {
    const Vector3 warm{0.25f, 0.19f, 0.125f}; // A lamp over every other panel
    for (const Side side : {Side::Far, Side::Near, Side::Left, Side::Right}) {
        const Wall w = wall(side);
        const bool end = side == Side::Far || side == Side::Near;
        for (int i = end ? -1 : -2; i <= (end ? 1 : 2); ++i) {
            const float u = static_cast<float>(i) * (end ? 4.0f : 3.8f);
            w.block(things, u - 0.16f, u + 0.16f, 3.56f, 3.64f, 0.0f, 0.12f, kBrass);
            w.sheet(lights, u - 0.14f, u + 0.14f, 3.52f, 3.555f, 0.10f, kShine);
            wash(w, u, 2.55f, 1.45f, 2.5f, warm);
            const Vector3 foot = w.at(u, 0.0f, 0.5f);
            washFloor(foot.x, foot.z, 1.5f, 1.5f, {0.050f, 0.038f, 0.025f});
        }
        w.block(things, -w.half(), w.half(), 0.0f, 0.14f, 0.0f, 0.03f, {{16, 16, 19, 255}, 0.5f, 0.0f});
        w.block(things, -w.half(), w.half(), 0.74f, 0.79f, 0.0f, 0.035f, {{58, 48, 34, 255}, 0.45f, 0.0f});
    }
    add(lights, {}, 1.0f, false, false, {2.4f, 1.9f, 1.3f});
    const Surface cover{{44, 46, 56, 255}, 0.85f, 0.0f};
    for (const float s : {-1.0f, 1.0f})
        for (const float z : {-4.6f, 4.6f}) { // Benches
            things.box({s * 6.9f, y0 + 0.40f, z}, {0.26f, 0.06f, 1.1f}, cover);
            for (const float e : {-0.9f, 0.9f}) things.box({s * 6.9f, y0 + 0.17f, z + e}, {0.20f, 0.17f, 0.04f}, kBlackMetal);
            shadow(s * 6.9f, z, 0.26f, 1.1f);
        }
}

// ------------------------------------------------------------------------------------------- the private club
void ClubScene::Builder::furnishClub() {
    const Surface oxblood{{112, 30, 24, 255}, 0.38f, 0.0f}, green{{26, 70, 48, 255}, 0.42f, 0.0f}, dark{{52, 28, 16, 255}, 0.35f, 0.0f}, whisky{{176, 92, 20, 255}, 0.12f, 0.0f};
    const Surface terracotta{{128, 66, 40, 255}, 0.7f, 0.0f};
    const Vector3 lampWarm{4.4f, 3.7f, 2.6f};
    otherTable(-4.75f, -4.3f, kWalnut, {0.14f, 0.62f, 0.08f}, lampWarm, true);
    otherTable(4.75f, 4.3f, kWalnut, {0.14f, 0.62f, 0.08f}, lampWarm, true);
    for (const float s : {-1.0f, 1.0f}) { // A corner to sit and watch
        const float x = -4.75f * s, z = 3.9f * s;
        roundTable(x, z, 0.62f, 0.34f, dark, kBrass);
        armchair(x, z - 0.95f, 0.0f, s > 0.0f ? oxblood : green, dark);
        armchair(x, z + 0.95f, PI, s > 0.0f ? oxblood : green, dark);
        glass(x - 0.12f, 0.62f, z + 0.10f, whisky);
        glass(x + 0.13f, 0.62f, z - 0.08f, whisky);
    }
    for (const float x : {-6.9f, 6.9f})
        for (const float z : {-8.3f, 8.3f}) plant(x, z, 1.55f, terracotta);
    const Wall near = wall(Side::Near), far = wall(Side::Far);
    for (const float u : {-3.4f, 3.4f}) cueRack(near, u, dark);
    // On the counter, and a cup on the mantelpiece
    for (int i = 0; i < 7; ++i) {
        const Vector3 at = far.at(-2.9f + 0.93f * static_cast<float>(i) + 0.12f * static_cast<float>(i % 3), 0.0f, 1.15f + 0.09f * static_cast<float>(i % 2));
        glass(at.x, 1.10f, at.z, i % 2 == 0 ? whisky : Surface{{214, 168, 60, 255}, 0.12f, 0.0f});
    }
    const Vector3 cup = near.at(0.0f, 0.0f, 0.18f);
    pillar(cup.x, cup.z, 2.24f, {{0.0f, 0.0f}, {0.09f, 0.0f}, {0.09f, 0.05f}, {0.03f, 0.08f}, {0.025f, 0.13f}, {0.09f, 0.20f}, {0.115f, 0.34f}, {0.105f, 0.34f}, {0.0f, 0.22f}}, kGold, 28);
    for (const float u : {-0.75f, 0.75f}) {
        const Vector3 c = near.at(u, 0.0f, 0.18f);
        pillar(c.x, c.z, 2.24f, {{0.0f, 0.0f}, {0.055f, 0.0f}, {0.014f, 0.05f}, {0.014f, 0.17f}, {0.035f, 0.19f}, {0.0f, 0.19f}}, kBrass, 16);
        pillar(c.x, c.z, 2.43f, {{0.0f, 0.0f}, {0.012f, 0.0f}, {0.012f, 0.13f}, {0.0f, 0.135f}}, kIvory, 12);
        ball(lights, {c.x, y0 + 2.60f, c.z}, 0.014f, kShine);
    }
    for (const float s : {-1.0f, 1.0f}) armchair(1.7f * s, 6.7f, 0.5f * -s, oxblood, dark); // By the fire
    add(lights, {}, 1.0f, false, false, {7.0f, 4.2f, 1.4f});
    // The picture lamps on the wallpaper, the bar on its floor, the fire on the boards
    for (const Side side : {Side::Left, Side::Right})
        for (const float u : {-3.9f, 0.0f, 3.9f}) wash(wall(side), u, 2.45f, 1.7f, 1.35f, {0.30f, 0.17f, 0.065f});
    washFloor(0.0f, -6.6f, 4.2f, 1.5f, {0.20f, 0.105f, 0.035f});
    washFloor(0.0f, 7.4f, 2.4f, 1.9f, {0.34f, 0.12f, 0.025f});
    shadow(0.0f, kL - 0.2f, 1.45f, 0.35f, 0.15f, 0.4f);
    shadow(0.0f, -kL + 0.75f, 3.35f, 0.72f, 0.30f, 0.6f);
    for (int i = 0; i < 5; ++i) shadow(-2.6f + 1.3f * static_cast<float>(i), -kL + 1.95f, 0.2f, 0.2f, 0.14f, 0.5f, true);
    for (const float x : {-kW + 0.45f, kW - 0.45f})
        for (const float z : {-3.9f, 3.9f}) shadow(x, z, 0.46f, 1.68f, 0.25f, 0.6f);
}

// ------------------------------------------------------------------------------------------- the final
void ClubScene::Builder::furnishArena() {
    const Surface navy{{24, 34, 78, 255}, 0.6f, 0.0f}, white{{214, 216, 224, 255}, 0.4f, 0.0f}, water{{150, 190, 214, 255}, 0.08f, 0.0f}, grey{{70, 74, 86, 255}, 0.45f, 0.0f};
    // Where the players sit, each with a table of their own, on one side
    for (const float s : {-1.0f, 1.0f}) {
        armchair(-3.85f, 1.05f * s, PI * 0.5f, navy, kBlackMetal);
        roundTable(-3.85f, 1.95f * s, 0.55f, 0.26f, white, kChrome);
        glass(-3.92f, 0.55f, 1.90f * s, water);
        pillar(-3.78f, 2.03f * s, 0.55f, {{0.0f, 0.0f}, {0.034f, 0.0f}, {0.034f, 0.15f}, {0.014f, 0.19f}, {0.014f, 0.215f}, {0.0f, 0.215f}}, water, 14);
        things.box({-3.62f, y0 + 0.565f, 2.02f * s}, {0.07f, 0.012f, 0.05f}, white); // A towel
    }
    // The scorer's desk on the other
    things.box({3.95f, y0 + 0.40f, 0.0f}, {0.32f, 0.40f, 1.15f}, {{16, 22, 52, 255}, 0.5f, 0.0f});
    things.box({3.95f, y0 + 0.82f, 0.0f}, {0.37f, 0.02f, 1.22f}, grey);
    shadow(3.95f, 0.0f, 0.36f, 1.2f, 0.35f, 0.6f);
    for (const float z : {-0.55f, 0.55f}) {
        things.box({3.90f, y0 + 1.03f, z}, {0.015f, 0.15f, 0.25f}, kBlackMetal);
        things.box({3.90f, y0 + 0.87f, z}, {0.05f, 0.03f, 0.05f}, kBlackMetal);
        lights.box({3.918f, y0 + 1.03f, z}, {0.002f, 0.135f, 0.235f}, {{120, 170, 255, 255}, 0.5f, 0.0f});
        chair(4.42f, z, -PI * 0.5f, navy);
    }
    MeshBuilder edge;
    edge.box({3.626f, y0 + 0.62f, 0.0f}, {0.003f, 0.012f, 1.15f}, kShine);
    // Cameras at the corners of the stage
    for (const float x : {-3.7f, 3.7f})
        for (const float z : {-5.7f, 5.7f}) {
            const float yaw = std::atan2(-x, -z), c = std::cos(yaw), s = std::sin(yaw);
            for (int i = 0; i < 3; ++i) {
                const float a = 2.0944f * static_cast<float>(i) + yaw;
                things.tube({{x + 0.42f * std::sin(a), y0, z + 0.42f * std::cos(a)}, {x, y0 + 1.12f, z}}, 0.018f, 8, grey);
            }
            pillar(x, z, 1.10f, {{0.05f, 0.0f}, {0.05f, 0.14f}, {0.0f, 0.14f}}, kBlackMetal, 14);
            things.box({x, y0 + 1.36f, z}, {0.10f, 0.12f, 0.24f}, kBlackMetal, yaw);
            things.box({x + 0.34f * s, y0 + 1.37f, z + 0.34f * c}, {0.055f, 0.055f, 0.12f}, grey, yaw);
            things.box({x + 0.02f * s, y0 + 1.51f, z + 0.02f * c}, {0.02f, 0.035f, 0.10f}, grey, yaw);
            lights.box({x + 0.10f * s, y0 + 1.53f, z + 0.10f * c}, {0.012f, 0.012f, 0.012f}, {{255, 40, 40, 255}, 0.5f, 0.0f});
            shadow(x, z, 0.45f, 0.45f, 0.35f, 0.4f, true);
        }
    // The cup, on its stand under the far screen
    things.box({0.0f, y0 + 0.46f, -7.7f}, {0.26f, 0.46f, 0.26f}, {{14, 18, 40, 255}, 0.3f, 0.0f});
    things.box({0.0f, y0 + 0.93f, -7.7f}, {0.29f, 0.015f, 0.29f}, kGold);
    pillar(0.0f, -7.7f, 0.945f, {{0.0f, 0.0f}, {0.13f, 0.0f}, {0.13f, 0.06f}, {0.05f, 0.10f}, {0.035f, 0.17f}, {0.06f, 0.21f}, {0.17f, 0.36f}, {0.20f, 0.52f}, {0.205f, 0.53f}, {0.19f, 0.53f}, {0.0f, 0.36f}}, kGold, 36);
    for (const float s : {-1.0f, 1.0f})
        things.tube({{s * 0.16f, y0 + 1.30f, -7.7f}, {s * 0.27f, y0 + 1.36f, -7.7f}, {s * 0.29f, y0 + 1.45f, -7.7f}, {s * 0.20f, y0 + 1.46f, -7.7f}}, 0.014f, 10, kGold);
    shadow(0.0f, -7.7f, 0.28f, 0.28f, 0.3f, 0.6f);
    washFloor(0.0f, -7.6f, 1.6f, 1.2f, {0.55f, 0.42f, 0.20f});
    wash(wall(Side::Far), 0.0f, 1.3f, 1.3f, 1.2f, {0.24f, 0.18f, 0.09f});
    // Lines of light along the floor of the stands, and what they throw
    for (const float s : {-1.0f, 1.0f}) {
        edge.box({s * 4.62f, y0 + 0.03f, 0.0f}, {0.006f, 0.012f, 7.4f}, kShine);
        for (const float z : {-5.0f, 0.0f, 5.0f}) washFloor(s * 4.3f, z, 1.1f, 3.4f, {0.02f, 0.09f, 0.34f});
    }
    add(edge, {}, 1.0f, false, false, {0.6f, 1.6f, 4.6f});
    add(lights, {}, 2.2f);
    for (const float s : {-1.0f, 1.0f}) things.tube({{s * 4.68f, y0 + 1.12f, -7.4f}, {s * 4.68f, y0 + 1.12f, 7.4f}}, 0.018f, 10, kChrome);
}

// ------------------------------------------------------------------------------------------- the loft
void ClubScene::Builder::furnishLoft() {
    const Surface oak{{120, 84, 54, 255}, 0.5f, 0.0f}, pot{{54, 52, 62, 255}, 0.6f, 0.0f}, leather{{122, 70, 40, 255}, 0.5f, 0.0f}, cola{{70, 24, 20, 255}, 0.1f, 0.0f};
    otherTable(-4.75f, 4.6f, {{34, 32, 40, 255}, 0.4f, 0.0f}, {0.30f, 0.10f, 0.62f}, {3.6f, 2.9f, 4.4f}, true);
    // Bulbs on a wire from wall to wall
    MeshBuilder wire;
    for (const float z : {-6.2f, -3.1f, 3.1f, 6.2f}) {
        std::vector<Vector3> path;
        constexpr int kBulbs = 10;
        for (int i = 0; i <= kBulbs; ++i) {
            const float t = static_cast<float>(i) / kBulbs * 2.0f - 1.0f;
            const Vector3 at{t * kW, y0 + 3.62f + 0.42f * t * t, z};
            path.push_back(at);
            if (i == 0 || i == kBulbs) continue;
            wire.lathe({at.x, at.y - 0.06f, at.z}, {{0.014f, 0.0f}, {0.014f, 0.06f}, {0.0f, 0.06f}}, 10, kBlackMetal);
            ball(lights, {at.x, at.y - 0.095f, at.z}, 0.036f, kShine);
        }
        wire.tube(path, 0.006f, 6, kBlackMetal);
    }
    add(wire, {}, 0.0f, true); // Out of the way of a look from above
    add(lights, {}, 1.0f, true, false, {5.2f, 3.2f, 1.3f});
    // Low tables before the sofas, plants, a lamp
    for (const float s : {-1.0f, 1.0f})
        for (const float z : {-3.5f, 3.5f}) {
            if (s < 0.0f && z > 0.0f) continue; // The other table stands there
            const float x = s * 5.75f;
            things.box({x, y0 + 0.36f, z}, {0.30f, 0.025f, 0.62f}, oak);
            for (const float e : {-1.0f, 1.0f})
                for (const float g : {-1.0f, 1.0f}) things.tube({{x + e * 0.25f, y0, z + g * 0.55f}, {x + e * 0.25f, y0 + 0.34f, z + g * 0.55f}}, 0.012f, 6, kBlackMetal);
            glass(x - 0.1f, 0.385f, z + 0.2f, cola);
            things.box({x + 0.06f, y0 + 0.395f, z - 0.25f}, {0.11f, 0.010f, 0.15f}, {{210, 60, 90, 255}, 0.4f, 0.0f}, 0.4f);
            shadow(x, z, 0.32f, 0.64f, 0.2f, 0.5f);
        }
    for (const float x : {-kW + 0.55f, kW - 0.55f})
        for (const float z : {-3.5f, 3.5f}) shadow(x, z, 0.48f, 1.46f, 0.25f, 0.62f);
    for (const float x : {-6.85f, 6.85f}) plant(x, -8.2f, 1.75f, pot);
    plant(6.9f, 0.0f, 1.3f, pot);
    // A games machine and a wall of speakers at the near end
    const Wall near = wall(Side::Near);
    const Surface cabinet{{30, 26, 58, 255}, 0.4f, 0.0f};
    for (const float u : {-4.6f, -5.5f}) {
        near.block(things, u - 0.36f, u + 0.36f, 0.0f, 1.0f, 0.1f, 0.85f, cabinet);
        near.block(things, u - 0.36f, u + 0.36f, 1.0f, 1.95f, 0.1f, 0.48f, cabinet);
        near.block(things, u - 0.36f, u + 0.36f, 1.72f, 1.95f, 0.1f, 0.72f, cabinet);
        MeshBuilder screen, sign;
        near.sheet(screen, u - 0.29f, u + 0.29f, 1.12f, 1.66f, 0.49f, kShine);
        near.sheet(sign, u - 0.33f, u + 0.33f, 1.76f, 1.91f, 0.725f, kShine);
        const Vector3 glow = u < -5.0f ? Vector3{0.2f, 1.5f, 2.2f} : Vector3{2.0f, 0.4f, 1.3f};
        add(screen, {}, 0.5f, false, false, glow);
        add(sign, {}, 1.4f, false, false, glow);
        const Vector3 at = near.at(u, 0.0f, 0.5f), throws = near.at(u, 0.0f, 1.3f);
        ball(things, near.at(u - 0.15f, 1.05f, 0.72f), 0.028f, {{210, 30, 40, 255}, 0.2f, 0.0f});
        near.block(things, u - 0.155f, u - 0.145f, 1.0f, 1.04f, 0.715f, 0.725f, kChrome);
        shadow(at.x, at.z, 0.4f, 0.4f, 0.2f, 0.6f);
        washFloor(throws.x, throws.z, 0.9f, 0.9f, Vector3Scale(glow, 0.13f));
    }
    for (const float u : {4.4f, 5.3f}) {
        const Vector3 at = near.at(u, 0.0f, 0.4f);
        near.block(things, u - 0.32f, u + 0.32f, 0.0f, 1.35f, 0.08f, 0.62f, {{26, 25, 29, 255}, 0.7f, 0.0f});
        for (const float y : {0.42f, 0.98f}) {
            const float r = y < 0.6f ? 0.24f : 0.17f;
            things.tube({near.at(u, y, 0.60f), near.at(u, y, 0.635f)}, r, 24, {{14, 14, 16, 255}, 0.5f, 0.0f});
            near.block(things, u - 0.05f, u + 0.05f, y - 0.05f, y + 0.05f, 0.62f, 0.645f, {{60, 60, 68, 255}, 0.35f, 0.4f});
        }
        shadow(at.x, at.z, 0.34f, 0.32f, 0.2f, 0.6f);
    }
    armchair(4.75f, 5.9f, -2.5f, leather, kBlackMetal);
    armchair(3.6f, 6.6f, 2.9f, leather, kBlackMetal);
    // The signs on the brick, and the window on the floor
    const Vector3 pink{0.50f, 0.045f, 0.22f}, cyan{0.03f, 0.30f, 0.42f};
    for (const Side side : {Side::Left, Side::Right}) {
        const Wall w = wall(side);
        const float swap = side == Side::Left ? 1.0f : -1.0f;
        wash(w, swap * 3.4f, 2.35f, 2.3f, 2.1f, pink);
        wash(w, -swap * 3.6f, 2.3f, 2.5f, 2.0f, cyan);
    }
    wash(near, 0.0f, 2.45f, 3.6f, 1.9f, pink);
    washFloor(0.0f, -7.4f, 6.0f, 2.2f, {0.07f, 0.05f, 0.17f});
}

// ------------------------------------------------------------------------------------------- the studio
void ClubScene::Builder::furnishStudio() {
    const Surface white{{240, 240, 244, 255}, 0.5f, 0.0f}, blue{{31, 79, 214, 255}, 0.75f, 0.0f}, yellow{{250, 184, 30, 255}, 0.75f, 0.0f};
    // Balls as big as a chair, solids and stripes
    struct Big {
        float x, z, r;
        int number;
    };
    constexpr std::array<Big, 10> kBig{{{-6.1f, -7.4f, 0.95f, 1}, {-4.55f, -8.0f, 0.55f, 10}, {-6.6f, -5.7f, 0.48f, 3}, {6.0f, -7.3f, 1.05f, 8}, {4.4f, -8.1f, 0.50f, 13},
                                        {6.0f, 7.4f, 0.95f, 2}, {4.4f, 8.0f, 0.60f, 14}, {6.7f, 5.8f, 0.45f, 5}, {-6.0f, 7.3f, 1.05f, 6}, {-4.3f, 8.1f, 0.52f, 9}}};
    things.setRoundness(1.0f); // Too big for corners to go unseen
    for (const Big& b : kBig) {
        const Vector3 at{b.x, y0 + b.r, b.z};
        Surface colour = ballColour(b.number > 8 ? b.number - 8 : b.number), ivory = kIvory;
        colour.roughness = ivory.roughness = 0.42f; // The bright walls would wash out a mirror
        if (b.number <= 8) {
            ball(things, at, b.r, colour);
        } else {
            ball(things, at, b.r, ivory, -1.0f, -0.52f);
            ball(things, at, b.r, colour, -0.52f, 0.52f);
            ball(things, at, b.r, ivory, 0.52f, 1.0f);
        }
        shadow(b.x, b.z, 0.62f * b.r, 0.62f * b.r, 0.5f * b.r, 0.55f, true);
    }
    // Painted on the floor: a ring round the carpet, and the spots of the set
    const auto flat = [&](float x, float z, float in, float out, const Surface& s) { things.lathe({x, y0 + 0.004f, z}, {{in, 0.0f}, {out, 0.0f}}, 64, s); };
    flat(0.0f, 0.0f, 4.05f, 4.22f, yellow);
    flat(0.0f, 0.0f, 4.36f, 4.42f, blue);
    for (int i = 0; i < 6; ++i) {
        const float a = PI / 6.0f + PI / 3.0f * static_cast<float>(i);
        Surface spot = ballColour(i + 1);
        spot.roughness = 0.6f;
        flat(5.6f * std::cos(a), 5.9f * std::sin(a), 0.0f, 0.52f, spot);
        flat(5.6f * std::cos(a), 5.9f * std::sin(a), 0.60f, 0.64f, spot);
    }
    // Blocks to sit on, and a rail of cues on either side
    for (const float s : {-1.0f, 1.0f}) {
        for (int i = -1; i <= 1; ++i) {
            const float z = 1.05f * static_cast<float>(i) - 3.6f * s;
            things.box({s * 6.6f, y0 + 0.23f, z}, {0.30f, 0.23f, 0.42f}, i == 0 ? (s < 0.0f ? yellow : blue) : white);
            shadow(s * 6.6f, z, 0.30f, 0.42f, 0.16f, 0.45f);
        }
        cueRack(wall(s < 0.0f ? Side::Left : Side::Right), 0.0f, white);
    }
    for (const Wall& w : walls()) {
        w.block(things, -w.half(), w.half(), 0.0f, 0.12f, 0.0f, 0.02f, white);
        w.block(things, -w.half(), w.half(), kH - 0.16f, kH, 0.0f, 0.10f, white);
    }
}

} // namespace snooker::renderer
