#include "app/renderer/club_scene.hpp"

#include "app/card/card_art.hpp"
#include "app/card/card_items.hpp"
#include "app/renderer/procedural_textures.hpp"
#include "app/rooms/room_art.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace snooker::renderer {

namespace {

using rooms::Art;

constexpr float kW = 7.5f, kL = 9.0f, kH = 4.6f; // Half width, half length and height of every room
const Surface kPaint{{255, 255, 255, 255}, 0.9f, 0.0f}, kShine{{255, 255, 255, 255}, 0.5f, 0.0f};
const Surface kBlackMetal{{22, 22, 25, 255}, 0.5f, 0.0f}, kBrass{{205, 160, 84, 255}, 0.3f, 1.0f}, kChrome{{170, 170, 176, 255}, 0.2f, 1.0f};
const Surface kWalnut{{70, 40, 22, 255}, 0.45f, 0.0f};

Texture2D upload(const cues::Picture& p, bool repeat) {
    Image img = GenImageColor(p.w, p.h, BLANK);
    std::copy(p.rgba.begin(), p.rgba.end(), static_cast<unsigned char*>(img.data));
    return proctex::upload(img, repeat);
}

// Along a wall as one sees it from the table: `u` to the right from its middle, y up from the floor, `off` out into the room.
enum class Side { Far, Near, Left, Right }; // -Z, +Z, -X, +X
struct Wall {
    Side side;
    float floor;
    float half() const { return side == Side::Far || side == Side::Near ? kW : kL; }
    Vector3 at(float u, float y, float off) const {
        switch (side) {
            case Side::Far: return {u, floor + y, -kL + off};
            case Side::Near: return {-u, floor + y, kL - off};
            case Side::Left: return {-kW + off, floor + y, -u};
            default: return {kW - off, floor + y, u};
        }
    }
    void sheet(MeshBuilder& mb, float u0, float u1, float y0, float y1, float off, const Surface& s, Vector2 from = {0, 1}, Vector2 to = {1, 0}) const {
        mb.quad(at(u0, y0, off), at(u1, y0, off), at(u1, y1, off), at(u0, y1, off), from, to, s);
    }
    void block(MeshBuilder& mb, float u0, float u1, float y0, float y1, float off0, float off1, const Surface& s) const {
        const Vector3 a = at(u0, y0, off0), b = at(u1, y1, off1);
        mb.box({0.5f * (a.x + b.x), 0.5f * (a.y + b.y), 0.5f * (a.z + b.z)}, {0.5f * std::fabs(b.x - a.x), 0.5f * std::fabs(b.y - a.y), 0.5f * std::fabs(b.z - a.z)}, s);
    }
};

} // namespace

// A room is a list of parts: what is matte or polished, what shines by itself, and what hangs over the table.
struct ClubScene::Builder {
    ClubScene& scene;
    PbrShader& shader;
    const SceneLighting& light;
    float y0;
    int quality;

    Wall wall(Side s) const { return {s, y0}; }
    std::array<Wall, 4> walls() const { return {wall(Side::Far), wall(Side::Near), wall(Side::Left), wall(Side::Right)}; }

    void add(const MeshBuilder& mb, Texture2D texture = {}, float glow = 0.0f, bool lamp = false, bool clear = false, Vector3 tint = {1, 1, 1}) {
        if (mb.empty()) return;
        Part p;
        p.mesh = mb.upload();
        p.material = LoadMaterialDefault();
        p.material.shader = shader.shader();
        p.texture = texture;
        if (texture.id != 0) p.material.maps[MATERIAL_MAP_DIFFUSE].texture = texture;
        p.glow = Vector3Scale(tint, glow);
        p.lamp = lamp;
        p.clear = clear;
        scene.parts_.push_back(p);
    }
    Texture2D art(Art a, int width) const { return upload(rooms::paint(a, quality >= 1 ? width : width / 2), rooms::repeats(a)); }
    void floor(MeshBuilder& mb, float x, float z, float up, const Surface& s, float across, float turn = 0.0f) const { // One picture is `across` metres wide
        const Vector3 c[4] = {{-x, y0 + up, z}, {x, y0 + up, z}, {x, y0 + up, -z}, {-x, y0 + up, -z}};
        const auto uv = [&](Vector3 p) { return Vector2{(p.x * std::cos(turn) + p.z * std::sin(turn)) / across, (p.z * std::cos(turn) - p.x * std::sin(turn)) / across}; };
        const Vector3 n{0, 1, 0};
        mb.triangle(c[0], c[1], c[2], n, n, n, uv(c[0]), uv(c[1]), uv(c[2]), s);
        mb.triangle(c[0], c[2], c[3], n, n, n, uv(c[0]), uv(c[2]), uv(c[3]), s);
    }
    void ceiling(const Surface& s) const {
        MeshBuilder mb;
        mb.quad({-kW, y0 + kH, -kL}, {kW, y0 + kH, -kL}, {kW, y0 + kH, kL}, {-kW, y0 + kH, kL}, s);
        const_cast<Builder*>(this)->add(mb);
    }
    void rods(MeshBuilder& mb, float x, float z, float from, const Surface& s) const {
        const Vector3 c = light.canopyCenter;
        for (const float sx : {-x, x})
            for (const float sz : {-z, z}) mb.box({c.x + sx, 0.5f * (from + y0 + kH), c.z + sz}, {0.004f, 0.5f * (y0 + kH - from), 0.004f}, s);
    }

    void plain();
    void club();
    void arena();
    void loft();
    void studio();
    void shades();
    void ring();
    void tubes();
    void panel(const Surface& metal, const Surface& trim);
};

void ClubScene::Builder::plain() {
    const Surface floorWood{{44, 31, 23, 255}, 0.42f, 0.0f};
    const Surface carpet{{30, 33, 42, 255}, 0.95f, 0.0f};
    const Surface wall{{24, 24, 28, 255}, 0.92f, 0.0f};
    const Surface wallPanel{{34, 33, 38, 255}, 0.75f, 0.0f};
    const Surface ceiling{{10, 10, 12, 255}, 0.95f, 0.0f};

    const float W = kW, L = kL, y1 = y0 + kH;

    MeshBuilder room;
    // Floor planks: strips with slight tone variation
    const int planks = quality >= 2 ? 60 : 20;
    for (int i = 0; i < planks; ++i) {
        const float x0 = -W + 2.0f * W * i / planks, x1 = -W + 2.0f * W * (i + 1) / planks;
        Surface s = floorWood;
        const int v = (i * 37) % 9 - 4;
        s.albedo.r = static_cast<unsigned char>(s.albedo.r + v);
        s.albedo.g = static_cast<unsigned char>(s.albedo.g + v);
        room.quad({x0, y0, -L}, {x0, y0, L}, {x1, y0, L}, {x1, y0, -L}, s);
    }
    // Tournament carpet under the table
    room.quad({-2.2f, y0 + 0.003f, -3.0f}, {-2.2f, y0 + 0.003f, 3.0f}, {2.2f, y0 + 0.003f, 3.0f}, {2.2f, y0 + 0.003f, -3.0f}, carpet);
    // Walls with recessed panels and a ceiling
    room.quad({-W, y0, -L}, {W, y0, -L}, {W, y1, -L}, {-W, y1, -L}, wall);
    room.quad({W, y0, L}, {-W, y0, L}, {-W, y1, L}, {W, y1, L}, wall);
    room.quad({-W, y0, L}, {-W, y0, -L}, {-W, y1, -L}, {-W, y1, L}, wall);
    room.quad({W, y0, -L}, {W, y0, L}, {W, y1, L}, {W, y1, -L}, wall);
    room.quad({-W, y1, -L}, {-W, y1, L}, {W, y1, L}, {W, y1, -L}, ceiling);
    for (int i = -3; i <= 3; ++i) {
        const float c = i * 2.0f, hw = 0.85f;
        room.quad({c - hw, y0 + 0.9f, -L + 0.02f}, {c + hw, y0 + 0.9f, -L + 0.02f}, {c + hw, y0 + 3.4f, -L + 0.02f}, {c - hw, y0 + 3.4f, -L + 0.02f}, wallPanel);
        room.quad({c + hw, y0 + 0.9f, L - 0.02f}, {c - hw, y0 + 0.9f, L - 0.02f}, {c - hw, y0 + 3.4f, L - 0.02f}, {c + hw, y0 + 3.4f, L - 0.02f}, wallPanel);
    }
    for (int i = -4; i <= 4; ++i) {
        const float c = i * 1.9f, hw = 0.8f;
        room.quad({-W + 0.02f, y0 + 0.9f, c + hw}, {-W + 0.02f, y0 + 0.9f, c - hw}, {-W + 0.02f, y0 + 3.4f, c - hw}, {-W + 0.02f, y0 + 3.4f, c + hw}, wallPanel);
        room.quad({W - 0.02f, y0 + 0.9f, c - hw}, {W - 0.02f, y0 + 0.9f, c + hw}, {W - 0.02f, y0 + 3.4f, c + hw}, {W - 0.02f, y0 + 3.4f, c - hw}, wallPanel);
    }
    add(room);
    // Satin graphite powder-coat: reads as a lit fixture from above instead of a black slab
    panel({{56, 56, 60, 255}, 0.55f, 0.0f}, {{196, 158, 82, 255}, 0.32f, 1.0f});
}

void ClubScene::Builder::panel(const Surface& metal, const Surface& trim) {
    // Canopy frame (black anodised) with lamp dividers and suspension rods
    const Vector3 c = light.canopyCenter;
    const float hx = light.canopyHalf.x, hz = light.canopyHalf.y;
    MeshBuilder frame;
    const float rim = 0.05f, depth = 0.10f;
    frame.box({c.x, c.y + depth * 0.5f + 0.004f, c.z}, {hx + rim, depth * 0.5f, hz + rim}, metal);
    // Brushed-gold band around the canopy's lower edge, matching the table's gold accents
    const float bandY = c.y + 0.012f, bandH = 0.008f;
    frame.box({c.x, bandY, c.z - hz - rim - 0.002f}, {hx + rim + 0.002f, bandH, 0.002f}, trim);
    frame.box({c.x, bandY, c.z + hz + rim + 0.002f}, {hx + rim + 0.002f, bandH, 0.002f}, trim);
    frame.box({c.x - hx - rim - 0.002f, bandY, c.z}, {0.002f, bandH, hz + rim + 0.002f}, trim);
    frame.box({c.x + hx + rim + 0.002f, bandY, c.z}, {0.002f, bandH, hz + rim + 0.002f}, trim);
    const float barY = c.y - 0.006f;
    for (int i = 1; i < 4; ++i) {
        const float x = c.x - hx + 2.0f * hx * i / 4.0f;
        frame.box({x, barY, c.z}, {0.012f, 0.006f, hz}, metal);
    }
    frame.box({c.x, barY, c.z}, {hx, 0.006f, 0.012f}, metal);
    frame.box({c.x, barY, c.z - hz}, {hx + rim, 0.008f, 0.010f}, metal);
    frame.box({c.x, barY, c.z + hz}, {hx + rim, 0.008f, 0.010f}, metal);
    frame.box({c.x - hx, barY, c.z}, {0.010f, 0.008f, hz + rim}, metal);
    frame.box({c.x + hx, barY, c.z}, {0.010f, 0.008f, hz + rim}, metal);
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sz = -1; sz <= 1; sz += 2) {
            const float rx = c.x + sx * (hx - 0.1f), rz = c.z + sz * (hz - 0.05f);
            const float ry0 = c.y + depth, ry1 = y0 + kH;
            frame.box({rx, 0.5f * (ry0 + ry1), rz}, {0.004f, 0.5f * (ry1 - ry0), 0.004f}, kChrome);
        }
    }
    add(frame, {}, 0.0f, true);

    MeshBuilder face;
    face.quad({c.x - hx, c.y, c.z - hz}, {c.x + hx, c.y, c.z - hz}, {c.x + hx, c.y, c.z + hz}, {c.x - hx, c.y, c.z + hz}, kShine);
    add(face, {}, 1.0f, true, false, light.canopyRadiance);
}

// ------------------------------------------------------------------------------------------- the private club
void ClubScene::Builder::club() {
    MeshBuilder boards, paper, carpet, wood, brass, seats, dark;
    floor(boards, kW, kL, 0.0f, {{205, 190, 176, 255}, 0.34f, 0.0f}, 0.8f, PI * 0.25f);
    add(boards, art(Art::Herringbone, 1024));
    carpet.quad({-1.9f, y0 + 0.006f, 2.85f}, {1.9f, y0 + 0.006f, 2.85f}, {1.9f, y0 + 0.006f, -2.85f}, {-1.9f, y0 + 0.006f, -2.85f}, {0, 1}, {1, 0}, {{255, 255, 255, 255}, 0.97f, 0.0f});
    add(carpet, art(Art::Rug, 1024));
    for (const Wall& w : walls()) w.sheet(paper, -w.half(), w.half(), 0.0f, kH, 0.0f, {{255, 255, 255, 255}, 0.7f, 0.0f}, {0, 1}, {w.half(), 0});
    add(paper, art(Art::Panelling, 512));
    ceiling({{40, 30, 24, 255}, 0.95f, 0.0f});
    for (int i = -2; i <= 2; ++i) wood.box({0.0f, y0 + kH - 0.10f, 3.6f * static_cast<float>(i)}, {kW, 0.10f, 0.11f}, kWalnut); // Beams

    // The bar at the far end: shelves lit from behind, the counter, a brass rail, stools
    const Wall far = wall(Side::Far), near = wall(Side::Near);
    MeshBuilder shelves;
    far.sheet(shelves, -3.6f, 3.6f, 0.62f, 3.99f, 0.05f, kPaint);
    add(shelves, art(Art::Bar, 2048), 0.95f);
    far.block(wood, -3.75f, -3.6f, 0.0f, 4.1f, 0.0f, 0.12f, kWalnut);
    far.block(wood, 3.6f, 3.75f, 0.0f, 4.1f, 0.0f, 0.12f, kWalnut);
    far.block(wood, -3.75f, 3.75f, 3.99f, 4.15f, 0.0f, 0.16f, kWalnut);
    far.block(wood, -3.3f, 3.3f, 0.0f, 1.04f, 0.95f, 1.35f, {{58, 32, 18, 255}, 0.4f, 0.0f});
    far.block(wood, -3.42f, 3.42f, 1.04f, 1.10f, 0.88f, 1.48f, {{96, 56, 30, 255}, 0.22f, 0.0f});
    for (int i = -4; i <= 4; ++i) far.block(wood, 0.72f * static_cast<float>(i) - 0.28f, 0.72f * static_cast<float>(i) + 0.28f, 0.22f, 0.92f, 1.35f, 1.375f, {{84, 48, 26, 255}, 0.4f, 0.0f});
    brass.tube({far.at(-3.3f, 0.16f, 1.50f), far.at(3.3f, 0.16f, 1.50f)}, 0.022f, 10, kBrass);
    for (int i = 0; i < 5; ++i) {
        const Vector3 foot = far.at(-2.6f + 1.3f * static_cast<float>(i), 0.0f, 1.95f);
        brass.lathe(foot, {{0.0f, 0.0f}, {0.20f, 0.0f}, {0.20f, 0.015f}, {0.03f, 0.05f}, {0.022f, 0.68f}}, 20, kBrass);
        seats.lathe(foot, {{0.02f, 0.68f}, {0.17f, 0.68f}, {0.19f, 0.71f}, {0.19f, 0.75f}, {0.15f, 0.78f}, {0.0f, 0.785f}}, 24, {{92, 26, 20, 255}, 0.42f, 0.0f});
    }

    // A fire at the near end
    MeshBuilder hearth;
    near.sheet(hearth, -1.25f, 1.25f, 0.0f, 2.1f, 0.10f, kPaint);
    add(hearth, art(Art::Fire, 512), 0.8f);
    near.block(wood, -1.45f, 1.45f, 2.1f, 2.24f, 0.0f, 0.36f, kWalnut);
    for (const float u : {-1.4f, 1.25f}) near.block(wood, u, u + 0.15f, 0.0f, 2.1f, 0.0f, 0.14f, kWalnut);

    // Along the sides: button-backed seats, framed paintings with a lamp over each, cue racks
    MeshBuilder hide;
    const Surface skin{{255, 255, 255, 255}, 0.40f, 0.0f};
    constexpr std::array<std::string_view, 6> kPaintings{"ink", "koi", "rack", "blossom", "sky", "thunder"};
    std::array<MeshBuilder, 6> canvas;
    int hung = 0;
    for (const Side side : {Side::Left, Side::Right}) {
        const Wall w = wall(side);
        for (const float u : {-3.9f, 3.9f}) {
            w.sheet(hide, u - 1.5f, u + 1.5f, 0.42f, 0.98f, 0.24f, skin, {0, 1.6f}, {8.6f, 0});
            const Vector3 a = w.at(u - 1.5f, 0.44f, 0.86f), b = w.at(u + 1.5f, 0.44f, 0.86f), c = w.at(u + 1.5f, 0.46f, 0.24f), d = w.at(u - 1.5f, 0.46f, 0.24f);
            hide.quad(a, b, c, d, {0, 1.8f}, {8.6f, 0}, skin);
            seats.tube({w.at(u - 1.55f, 0.98f, 0.17f), w.at(u + 1.55f, 0.98f, 0.17f)}, 0.075f, 14, {{96, 30, 22, 255}, 0.40f, 0.0f});
            for (const float e : {-1.6f, 1.6f}) {
                w.block(seats, u + e - 0.10f, u + e + 0.10f, 0.10f, 0.66f, 0.05f, 0.88f, {{84, 26, 19, 255}, 0.42f, 0.0f});
                seats.tube({w.at(u + e, 0.68f, 0.05f), w.at(u + e, 0.68f, 0.90f)}, 0.10f, 14, {{96, 30, 22, 255}, 0.40f, 0.0f});
            }
            w.block(seats, u - 1.55f, u + 1.55f, 0.12f, 0.43f, 0.05f, 0.85f, {{74, 23, 17, 255}, 0.45f, 0.0f});
            w.block(dark, u - 1.6f, u + 1.6f, 0.0f, 0.12f, 0.10f, 0.80f, kBlackMetal);
        }
        for (const float u : {-3.9f, 0.0f, 3.9f}) {
            const float h = 0.52f, wide = h * card::kWide / card::kHigh, y = 2.05f;
            w.sheet(canvas[static_cast<std::size_t>(hung++ % 6)], u - wide, u + wide, y - h, y + h, 0.045f, kPaint);
            w.block(brass, u - wide - 0.06f, u + wide + 0.06f, y + h, y + h + 0.06f, 0.0f, 0.06f, kBrass);
            w.block(brass, u - wide - 0.06f, u + wide + 0.06f, y - h - 0.06f, y - h, 0.0f, 0.06f, kBrass);
            w.block(brass, u - wide - 0.06f, u - wide, y - h, y + h, 0.0f, 0.06f, kBrass);
            w.block(brass, u + wide, u + wide + 0.06f, y - h, y + h, 0.0f, 0.06f, kBrass);
            brass.tube({w.at(u - 0.28f, y + h + 0.16f, 0.20f), w.at(u + 0.28f, y + h + 0.16f, 0.20f)}, 0.028f, 12, kBrass);
            brass.tube({w.at(u, y + h + 0.05f, 0.03f), w.at(u, y + h + 0.16f, 0.20f)}, 0.009f, 8, kBrass);
        }
    }
    add(hide, art(Art::Leather, 256));
    for (std::size_t i = 0; i < canvas.size(); ++i) {
        const int item = card::itemIndex(card::Part::Background, kPaintings[i]);
        add(canvas[i], upload(card::paintBackground(item, 512), false), 0.42f);
    }
    add(wood);
    add(brass);
    add(seats);
    add(dark);
    shades();
}

// Three shades of green glass on a brass bar
void ClubScene::Builder::shades() {
    const Vector3 c = light.canopyCenter;
    MeshBuilder brass, glass, inside;
    for (int i = -1; i <= 1; ++i) {
        const Vector3 at{c.x, c.y, c.z + static_cast<float>(i) * light.canopyHalf.y * 0.66f};
        glass.lathe(at, {{0.300f, -0.02f}, {0.292f, 0.03f}, {0.235f, 0.12f}, {0.130f, 0.185f}, {0.055f, 0.205f}}, 36, {{14, 74, 46, 255}, 0.18f, 0.0f});
        brass.lathe(at, {{0.303f, -0.028f}, {0.306f, -0.012f}, {0.300f, 0.0f}}, 36, kBrass);
        brass.lathe(at, {{0.060f, 0.20f}, {0.045f, 0.25f}, {0.014f, 0.27f}, {0.012f, 0.42f}}, 20, kBrass);
        inside.lathe(at, {{0.0f, 0.045f}, {0.285f, 0.022f}}, 36, kShine);
    }
    const float bar = c.y + 0.42f, long2 = light.canopyHalf.y * 0.86f;
    brass.tube({{c.x, bar, c.z - long2}, {c.x, bar, c.z + long2}}, 0.016f, 12, kBrass);
    for (const float z : {-0.5f, 0.5f}) brass.box({c.x, 0.5f * (bar + y0 + kH), c.z + z * light.canopyHalf.y}, {0.005f, 0.5f * (y0 + kH - bar), 0.005f}, kBrass);
    add(glass, {}, 0.0f, true);
    add(brass, {}, 0.0f, true);
    add(inside, {}, 1.5f, true, false, light.canopyRadiance);
}

// ------------------------------------------------------------------------------------------- the final
void ClubScene::Builder::arena() {
    MeshBuilder ground, steps, walls4, screens, people, strips, truss, beams, line, seam;
    floor(ground, kW, kL, 0.0f, {{15, 17, 26, 255}, 0.24f, 0.0f}, 1.0f);
    add(ground);
    // The stage: a carpet with a line of light round it
    MeshBuilder carpet;
    carpet.box({0.0f, y0 + 0.03f, 0.0f}, {2.45f, 0.03f, 3.35f}, {{20, 32, 74, 255}, 0.93f, 0.0f});
    add(carpet);
    for (const float s : {-1.0f, 1.0f}) {
        line.box({s * 2.46f, y0 + 0.03f, 0.0f}, {0.012f, 0.012f, 3.37f}, kShine);
        line.box({0.0f, y0 + 0.03f, s * 3.36f}, {2.47f, 0.012f, 0.012f}, kShine);
    }
    add(line, {}, 1.0f, false, false, {0.6f, 1.6f, 4.6f});
    for (const Wall& w : walls()) w.sheet(walls4, -w.half(), w.half(), 0.0f, kH, 0.0f, {{12, 15, 28, 255}, 0.9f, 0.0f});
    add(walls4);
    ceiling({{7, 8, 14, 255}, 0.95f, 0.0f});

    for (const Side side : {Side::Far, Side::Near}) {
        const Wall w = wall(side);
        w.sheet(screens, -5.6f, 5.6f, 0.75f, 4.11f, 0.12f, kPaint);
        w.block(steps, -5.75f, 5.75f, 0.60f, 0.75f, 0.0f, 0.18f, kBlackMetal);
        w.block(steps, -5.75f, 5.75f, 4.11f, 4.26f, 0.0f, 0.18f, kBlackMetal);
        for (const float u : {-5.75f, 5.6f}) w.block(steps, u, u + 0.15f, 0.60f, 4.26f, 0.0f, 0.18f, kBlackMetal);
    }
    add(screens, art(Art::Screen, 2048), 0.85f);

    // Four rows of people on either side, behind a ribbon of light
    constexpr int kRows = 4;
    for (const Side side : {Side::Left, Side::Right}) {
        const Wall w = wall(side);
        const float reach = 7.4f;
        w.block(steps, -reach, reach, 0.0f, 0.86f, 0.0f, 2.86f, {{9, 11, 22, 255}, 0.7f, 0.0f});
        w.sheet(strips, -reach, reach, 0.36f, 0.68f, 2.87f, kPaint, {0, 1}, {2.0f * reach / 1.6f, 0});
        for (int row = 0; row < kRows; ++row) {
            const auto r = static_cast<float>(row);
            const float off = 2.55f - 0.62f * r, up = 0.62f + 0.42f * r;
            w.sheet(people, -reach, reach, up, up + 1.1f, off, kPaint, {0.37f * r, 1}, {0.37f * r + 2.0f * reach / 4.0f, 0});
            if (row > 0) w.block(steps, -reach, reach, 0.0f, up + 0.16f, 0.0f, off + 0.10f, {{9, 11, 22, 255}, 0.7f, 0.0f});
        }
        w.block(steps, -reach, reach, 0.94f, 0.97f, 2.80f, 2.84f, kChrome); // Hand rail
    }
    add(people, art(Art::Crowd, 1024), 0.95f);
    add(strips, art(Art::Ribbon, 256), 1.3f);

    // Trusses with lamps, and their light in the haze
    for (const float x : {-3.1f, 3.1f}) {
        for (const float dy : {0.0f, 0.24f})
            for (const float dx : {-0.12f, 0.12f}) truss.tube({{x + dx, y0 + 4.05f + dy, -kL}, {x + dx, y0 + 4.05f + dy, kL}}, 0.018f, 8, {{60, 62, 70, 255}, 0.35f, 1.0f});
        for (int i = -4; i <= 4; ++i) {
            const float z = 1.9f * static_cast<float>(i), toward = x > 0.0f ? -1.0f : 1.0f;
            truss.lathe({x, y0 + 3.72f, z}, {{0.10f, 0.0f}, {0.11f, 0.04f}, {0.09f, 0.24f}, {0.02f, 0.30f}}, 16, kBlackMetal);
            seam.lathe({x, y0 + 3.725f, z}, {{0.0f, 0.0f}, {0.092f, 0.0f}}, 16, kShine);
            if (i % 2 == 0) { // Two sheets across each other
                const Vector3 top{x, y0 + 3.72f, z}, foot{x + toward * 1.5f, y0 + 0.1f, z};
                for (const Vector3 half : {Vector3{0, 0, 0.75f}, Vector3{0.68f, 0, 0}})
                    beams.quad(Vector3Subtract(foot, half), Vector3Add(foot, half), Vector3Add(top, half), Vector3Subtract(top, half), {0, 1}, {1, 0}, kShine);
            }
        }
    }
    add(steps);
    add(truss);
    add(seam, {}, 1.0f, false, false, {7.0f, 8.0f, 9.5f});
    ring();
    add(beams, art(Art::Beam, 128), 0.8f, false, true);
}

// A ring of light in a black frame
void ClubScene::Builder::ring() {
    const Vector3 c = light.canopyCenter;
    const float hx = light.canopyHalf.x, hz = light.canopyHalf.y, wide = 0.17f;
    MeshBuilder frame, face, edge;
    for (const float s : {-1.0f, 1.0f}) {
        frame.box({c.x + s * (hx - wide * 0.5f), c.y + 0.05f, c.z}, {wide * 0.5f + 0.02f, 0.045f, hz + 0.02f}, kBlackMetal);
        frame.box({c.x, c.y + 0.05f, c.z + s * (hz - wide * 0.5f)}, {hx + 0.02f, 0.045f, wide * 0.5f + 0.02f}, kBlackMetal);
        const float x0 = c.x + s * hx, x1 = c.x + s * (hx - wide), z0 = c.z + s * hz, z1 = c.z + s * (hz - wide);
        face.quad({x0, c.y, c.z - hz}, {x1, c.y, c.z - hz}, {x1, c.y, c.z + hz}, {x0, c.y, c.z + hz}, kShine);
        face.quad({c.x - hx + wide, c.y, z0}, {c.x + hx - wide, c.y, z0}, {c.x + hx - wide, c.y, z1}, {c.x - hx + wide, c.y, z1}, kShine);
        edge.box({c.x + s * (hx + 0.022f), c.y + 0.05f, c.z}, {0.002f, 0.007f, hz + 0.022f}, kShine);
        edge.box({c.x, c.y + 0.05f, c.z + s * (hz + 0.022f)}, {hx + 0.022f, 0.007f, 0.002f}, kShine);
    }
    rods(frame, hx - 0.08f, hz - 0.08f, c.y + 0.09f, kChrome);
    add(frame, {}, 0.0f, true);
    add(face, {}, 1.4f, true, false, light.canopyRadiance);
    add(edge, {}, 1.0f, true, false, {0.6f, 1.6f, 4.6f});
}

// ------------------------------------------------------------------------------------------- the loft
void ClubScene::Builder::loft() {
    MeshBuilder ground, bricks, city, frame, eight, shot, name, pipes, seats, cushions, dark;
    floor(ground, kW, kL, 0.0f, {{200, 198, 210, 255}, 0.24f, 0.0f}, 3.0f);
    add(ground, art(Art::Concrete, 1024));
    MeshBuilder carpet;
    carpet.quad({-1.95f, y0 + 0.006f, 2.9f}, {1.95f, y0 + 0.006f, 2.9f}, {1.95f, y0 + 0.006f, -2.9f}, {-1.95f, y0 + 0.006f, -2.9f}, {{34, 28, 48, 255}, 0.97f, 0.0f});
    add(carpet);
    for (const Wall& w : walls()) w.sheet(bricks, -w.half(), w.half(), 0.0f, kH, 0.0f, {{225, 215, 220, 255}, 0.86f, 0.0f}, {0, kH / 0.6f}, {2.0f * w.half(), 0});
    add(bricks, art(Art::Brick, 512));
    ceiling({{26, 24, 32, 255}, 0.95f, 0.0f});

    // The city behind black iron at the far end
    const Wall far = wall(Side::Far), near = wall(Side::Near);
    far.sheet(city, -6.2f, 6.2f, 0.55f, 3.96f, 0.03f, kPaint);
    add(city, art(Art::Skyline, 2048), 1.25f);
    for (int i = 0; i <= 8; ++i) {
        const float u = -6.2f + 1.55f * static_cast<float>(i), half = i % 2 == 0 ? 0.045f : 0.022f;
        far.block(frame, u - half, u + half, 0.50f, 4.01f, 0.0f, 0.10f, kBlackMetal);
    }
    for (const float y : {0.50f, 1.40f, 2.55f, 3.92f}) far.block(frame, -6.25f, 6.25f, y, y + 0.05f, 0.0f, 0.09f, kBlackMetal);
    far.block(frame, -6.4f, 6.4f, 0.38f, 0.50f, 0.0f, 0.24f, {{60, 48, 52, 255}, 0.7f, 0.0f});

    // Signs
    for (const Side side : {Side::Left, Side::Right}) {
        const Wall w = wall(side);
        const float swap = side == Side::Left ? 1.0f : -1.0f;
        w.sheet(eight, swap * 3.4f - 1.0f, swap * 3.4f + 1.0f, 1.35f, 3.35f, 0.08f, kPaint);
        w.sheet(shot, -swap * 3.6f - 1.45f, -swap * 3.6f + 1.45f, 1.55f, 3.09f, 0.08f, kPaint);
    }
    near.sheet(name, -2.6f, 2.6f, 1.75f, 3.22f, 0.08f, kPaint);
    const Surface pipe{{70, 66, 74, 255}, 0.45f, 0.0f};
    for (const float x : {-6.6f, -6.2f, 6.4f}) pipes.tube({{x, y0 + 4.25f, -kL}, {x, y0 + 4.25f, kL}}, 0.07f, 12, pipe);
    for (int i = -2; i <= 2; ++i) pipes.box({0.0f, y0 + kH - 0.13f, 3.5f * static_cast<float>(i)}, {kW, 0.13f, 0.08f}, kBlackMetal);

    // Low sofas under the signs
    const Surface cloth{{58, 44, 92, 255}, 0.9f, 0.0f}, pillow{{196, 60, 122, 255}, 0.9f, 0.0f}, pillow2{{40, 150, 178, 255}, 0.9f, 0.0f};
    for (const Side side : {Side::Left, Side::Right}) {
        const Wall w = wall(side);
        for (const float u : {-3.5f, 3.5f}) {
            w.block(seats, u - 1.25f, u + 1.25f, 0.14f, 0.42f, 0.18f, 0.98f, cloth);
            w.block(seats, u - 1.25f, u + 1.25f, 0.42f, 0.84f, 0.10f, 0.32f, cloth);
            for (const float e : {-1.35f, 1.35f}) w.block(seats, u + e - 0.11f, u + e + 0.11f, 0.14f, 0.60f, 0.10f, 0.98f, cloth);
            w.block(cushions, u - 1.05f, u - 0.68f, 0.43f, 0.76f, 0.33f, 0.45f, pillow);
            w.block(cushions, u + 0.62f, u + 0.99f, 0.43f, 0.76f, 0.33f, 0.45f, pillow2);
            w.block(dark, u - 1.3f, u + 1.3f, 0.0f, 0.14f, 0.24f, 0.90f, kBlackMetal);
        }
    }
    add(frame);
    add(pipes);
    add(seats);
    add(cushions);
    add(dark);
    tubes();
    add(eight, art(Art::NeonEight, 512), 2.6f, false, true);
    add(shot, art(Art::NeonShot, 640), 2.6f, false, true);
    add(name, art(Art::NeonName, 1024), 2.6f, false, true);
}

// Two bare tubes along the table, and a thin line of colour outside each
void ClubScene::Builder::tubes() {
    const Vector3 c = light.canopyCenter;
    const float hx = light.canopyHalf.x * 0.62f, hz = light.canopyHalf.y;
    MeshBuilder frame, face, pink, cyan;
    for (const float s : {-1.0f, 1.0f}) {
        frame.box({c.x + s * hx, c.y + 0.065f, c.z}, {0.075f, 0.022f, hz + 0.03f}, kBlackMetal);
        face.tube({{c.x + s * hx, c.y + 0.012f, c.z - hz}, {c.x + s * hx, c.y + 0.012f, c.z + hz}}, 0.030f, 14, kShine);
        (s < 0.0f ? pink : cyan).box({c.x + s * (hx + 0.082f), c.y + 0.065f, c.z}, {0.005f, 0.012f, hz + 0.03f}, kShine);
        frame.box({c.x, c.y + 0.065f, c.z + s * hz * 0.7f}, {hx, 0.012f, 0.018f}, kBlackMetal);
    }
    rods(frame, hx, hz * 0.7f, c.y + 0.08f, kBlackMetal);
    add(frame, {}, 0.0f, true);
    add(face, {}, 1.7f, true, false, light.canopyRadiance);
    add(pink, {}, 1.0f, true, false, {5.0f, 0.5f, 2.4f});
    add(cyan, {}, 1.0f, true, false, {0.4f, 3.6f, 5.0f});
}

// ------------------------------------------------------------------------------------------- the studio
void ClubScene::Builder::studio() {
    MeshBuilder ground, ends, sides, top;
    floor(ground, kW, kL, 0.0f, {{214, 214, 220, 255}, 0.42f, 0.0f}, 1.0f);
    add(ground);
    MeshBuilder carpet;
    carpet.quad({-2.1f, y0 + 0.005f, 3.0f}, {2.1f, y0 + 0.005f, 3.0f}, {2.1f, y0 + 0.005f, -3.0f}, {-2.1f, y0 + 0.005f, -3.0f}, {{31, 79, 214, 255}, 0.95f, 0.0f});
    add(carpet);
    for (const Side side : {Side::Far, Side::Near}) wall(side).sheet(ends, -kW, kW, 0.0f, kH, 0.0f, kPaint);
    add(ends, art(Art::Columns, 2048));
    const Surface blue{{31, 79, 214, 255}, 0.9f, 0.0f}, orange{{255, 165, 26, 255}, 0.9f, 0.0f}, green{{15, 122, 69, 255}, 0.9f, 0.0f}, red{{200, 30, 40, 255}, 0.9f, 0.0f};
    for (const Side side : {Side::Left, Side::Right}) {
        const Wall w = wall(side);
        const bool left = side == Side::Left;
        w.sheet(sides, -kL, -3.0f, 0.0f, kH, 0.0f, left ? green : red);
        w.sheet(sides, -3.0f, 3.0f, 0.0f, kH, 0.0f, left ? red : orange);
        w.sheet(sides, 3.0f, kL, 0.0f, kH, 0.0f, left ? orange : blue);
    }
    add(sides);
    ceiling({{236, 236, 240, 255}, 0.95f, 0.0f});
    panel({{246, 246, 248, 255}, 0.5f, 0.0f}, {{31, 79, 214, 255}, 0.4f, 0.0f});
}

void ClubScene::init(PbrShader& shader, const SceneLighting& light, float floorY, int quality, rooms::Room room) {
    shutdown();
    Builder b{*this, shader, light, floorY, quality};
    switch (room) {
        case rooms::Room::Plain: b.plain(); break;
        case rooms::Room::Club: b.club(); break;
        case rooms::Room::Arena: b.arena(); break;
        case rooms::Room::Loft: b.loft(); break;
        case rooms::Room::Studio: b.studio(); break;
    }
}

void ClubScene::shutdown() {
    for (Part& p : parts_) {
        UnloadMesh(p.mesh);
        if (p.texture.id != 0) UnloadTexture(p.texture);
        p.material.shader = Shader{};
        RL_FREE(p.material.maps);
    }
    parts_.clear();
}

void ClubScene::draw(PbrShader& shader, bool hideLamp) const {
    rlDisableBackfaceCulling();
    shader.setSurfaceOverride(false);
    shader.setClearcoat(0.0f);
    shader.setModel(ShadingModel::Standard);
    bool shining = false;
    for (const Part& p : parts_) {
        if (p.lamp && hideLamp) continue;
        const bool shines = p.glow.x + p.glow.y + p.glow.z > 0.0f;
        if (shines) shader.setEmissive(p.glow);
        if (shines != shining) shader.setModel(shines ? ShadingModel::Emissive : ShadingModel::Standard);
        shining = shines;
        if (p.clear) { // Last in the list: it lies over the rest
            rlDrawRenderBatchActive();
            rlDisableDepthMask();
        }
        DrawMesh(p.mesh, p.material, MatrixIdentity());
        if (p.clear) rlEnableDepthMask();
    }
    shader.setModel(ShadingModel::Standard);
    rlEnableBackfaceCulling();
}

} // namespace snooker::renderer
