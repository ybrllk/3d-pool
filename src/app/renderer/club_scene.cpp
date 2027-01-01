#include "app/renderer/club_scene.hpp"

#include "app/card/card_art.hpp"
#include "app/renderer/procedural_textures.hpp"
#include "app/renderer/room_builder.hpp"

#include <rlgl.h>

#include <algorithm>
#include <bit>

namespace snooker::renderer {

using rooms::Art;

Texture2D ClubScene::Builder::picture(const cues::Picture& p, bool repeat) {
    Image img = GenImageColor(p.w, p.h, BLANK);
    std::copy(p.rgba.begin(), p.rgba.end(), static_cast<unsigned char*>(img.data));
    return proctex::upload(img, repeat);
}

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
    add(boards, art(Art::Herringbone));
    carpet.quad({-1.9f, y0 + 0.006f, 2.85f}, {1.9f, y0 + 0.006f, 2.85f}, {1.9f, y0 + 0.006f, -2.85f}, {-1.9f, y0 + 0.006f, -2.85f}, {0, 1}, {1, 0}, {{255, 255, 255, 255}, 0.97f, 0.0f});
    add(carpet, art(Art::Rug));
    for (const Wall& w : walls()) w.sheet(paper, -w.half(), w.half(), 0.0f, kH, 0.0f, {{255, 255, 255, 255}, 0.7f, 0.0f}, {0, 1}, {w.half(), 0});
    add(paper, art(Art::Panelling));
    ceiling({{40, 30, 24, 255}, 0.95f, 0.0f});
    for (int i = -2; i <= 2; ++i) wood.box({0.0f, y0 + kH - 0.10f, 3.6f * static_cast<float>(i)}, {kW, 0.10f, 0.11f}, kWalnut); // Beams

    // The bar at the far end: shelves lit from behind, the counter, a brass rail, stools
    const Wall far = wall(Side::Far), near = wall(Side::Near);
    MeshBuilder shelves;
    far.sheet(shelves, -3.6f, 3.6f, 0.62f, 3.99f, 0.05f, kPaint);
    add(shelves, art(Art::Bar), 0.95f);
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
    add(hearth, art(Art::Fire), 0.8f);
    near.block(wood, -1.45f, 1.45f, 2.1f, 2.24f, 0.0f, 0.36f, kWalnut);
    for (const float u : {-1.4f, 1.25f}) near.block(wood, u, u + 0.15f, 0.0f, 2.1f, 0.0f, 0.14f, kWalnut);

    // Along the sides: button-backed seats, framed paintings with a lamp over each, cue racks
    MeshBuilder hide;
    const Surface skin{{255, 255, 255, 255}, 0.40f, 0.0f};
    constexpr std::array kPaintings{Art::CanvasInk, Art::CanvasKoi, Art::CanvasRack, Art::CanvasBlossom, Art::CanvasSky, Art::CanvasThunder};
    std::array<MeshBuilder, kPaintings.size()> canvas;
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
    add(hide, art(Art::Leather));
    for (std::size_t i = 0; i < canvas.size(); ++i) add(canvas[i], art(kPaintings[i]), 0.42f);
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
// One piece of a room from Blender. Its light is saved in its points, so it is shown as it is.
void ClubScene::Builder::show(const RoomModelPart& part, Texture2D picture, float across, float polish, float gain) {
    const auto count = part.positions.size() / 3;
    Mesh mesh{};
    mesh.vertexCount = static_cast<int>(count);
    mesh.triangleCount = static_cast<int>(part.indices.size() / 3);
    const auto room = [](std::size_t n) { return RL_MALLOC(n); }; // UnloadMesh frees it
    mesh.vertices = static_cast<float*>(room(count * 3 * sizeof(float)));
    mesh.colors = static_cast<unsigned char*>(room(count * 4));
    mesh.indices = static_cast<unsigned short*>(room(part.indices.size() * sizeof(unsigned short)));
    std::vector<float> at = part.positions;
    for (std::size_t i = 1; i < at.size(); i += 3) at[i] += y0;
    std::copy(at.begin(), at.end(), mesh.vertices);
    std::copy(part.light.begin(), part.light.end(), mesh.colors);
    std::copy(part.indices.begin(), part.indices.end(), mesh.indices);
    if (picture.id != 0) { // Laid flat over it
        mesh.texcoords = static_cast<float*>(room(count * 2 * sizeof(float)));
        for (std::size_t i = 0; i < count; ++i) mesh.texcoords[2 * i] = at[3 * i] / across, mesh.texcoords[2 * i + 1] = at[3 * i + 2] / across;
    }
    UploadMesh(&mesh, false);
    Part p;
    p.mesh = mesh;
    p.material = shader.material();
    p.texture = picture;
    if (picture.id != 0) p.material.maps[MATERIAL_MAP_DIFFUSE].texture = picture;
    const float bright = part.bright * gain;
    p.glow = {bright, bright, bright};
    p.polish = polish;
    p.box = boxAround(at);
    scene.parts_.push_back(p);
}

void ClubScene::Builder::arena() {
    const auto& model = arenaModel();
    if (!model) return plain(); // Never: the file is part of the program, and a test reads it
    for (const RoomModelPart& part : *model)
        if (part.piece == RoomPiece::Floor) show(part, {}, 1.0f, 0.34f, 0.55f);
    for (const RoomModelPart& part : *model) {
        if (part.piece == carpetUnder(table)) show(part, art(Art::Weave), 0.64f, 0.0f, 1.9f);
        else if (part.piece == RoomPiece::Still || part.piece == RoomPiece::Glow) show(part);
    }
    // What the lamps of the rig throw in the haze, hardly to be seen
    MeshBuilder beams;
    for (const float x : {-3.1f, 3.1f})
        for (int i = -2; i <= 2; ++i) {
            const float z = 3.8f * static_cast<float>(i), toward = x > 0.0f ? -1.0f : 1.0f;
            const Vector3 top{x, y0 + 3.50f, z}, foot{x + toward * 1.5f, y0 + 0.1f, z * 0.8f};
            for (const Vector3 half : {Vector3{0, 0, 0.75f}, Vector3{0.68f, 0, 0}})
                beams.quad(Vector3Subtract(foot, half), Vector3Add(foot, half), Vector3Add(top, half), Vector3Subtract(top, half), {0, 1}, {1, 0}, kShine);
        }
    // The screens at both ends, dim and still, and the name on the scorer's desk
    MeshBuilder screens, sign;
    for (const Side side : {Side::Far, Side::Near}) wall(side).sheet(screens, -3.1f, 3.1f, 1.525f, 3.465f, 0.524f, kShine);
    if (scene.boardPicture_.w > 0) scene.board_ = picture(scene.boardPicture_, false);
    add(screens, scene.board_, scene.board_.id != 0 ? 0.40f : 0.01f);
    wall(Side::Right).sheet(sign, -0.72f, 0.72f, 0.23f, 0.47f, kW - 3.609f, kShine);
    add(sign, art(Art::Sign), 0.20f);
    ring();
    add(beams, art(Art::Beam), 0.05f, false, true);
    MeshBuilder halo; // The blue line on the floor round the stage
    const float hx = 2.506f, hz = 3.406f, wide = 0.34f, up = y0 - 0.050f;
    for (const float s : {-1.0f, 1.0f}) {
        halo.quad({s * (hx + wide), up, hz + wide}, {s * (hx + wide), up, -hz - wide}, {s * hx, up, -hz}, {s * hx, up, hz}, {0.5f, 1.0f}, {0.5f, 0.0f}, kShine);
        halo.quad({-hx - wide, up, s * (hz + wide)}, {hx + wide, up, s * (hz + wide)}, {hx, up, s * hz}, {-hx, up, s * hz}, {0.5f, 1.0f}, {0.5f, 0.0f}, kShine);
    }
    add(halo, art(Art::Beam), 1.0f, false, true, {0.02f, 0.11f, 0.60f});
}

// A slim ring of soft white light with round corners, in a black frame
void ClubScene::Builder::ring() {
    const Vector3 c = light.canopyCenter;
    const float hx = light.canopyHalf.x, hz = light.canopyHalf.y, wide = 0.16f, rim = 0.03f, high = 0.10f;
    constexpr int kRound = 8;
    const auto loop = [&](float x, float z, float r, float up) {
        std::vector<Vector3> out;
        for (int q = 0; q < 4; ++q) {
            const float sx = q == 0 || q == 3 ? 1.0f : -1.0f, sz = q < 2 ? 1.0f : -1.0f;
            for (int i = 0; i <= kRound; ++i) {
                const float a = PI * 0.5f * (static_cast<float>(q) + static_cast<float>(i) / kRound);
                out.push_back({c.x + sx * (x - r) + r * std::cos(a), c.y + up, c.z + sz * (z - r) + r * std::sin(a)});
            }
        }
        return out;
    };
    const auto band = [](MeshBuilder& mb, const std::vector<Vector3>& a, const std::vector<Vector3>& b, const Surface& s) {
        for (std::size_t i = 0; i < a.size(); ++i) {
            const std::size_t j = (i + 1) % a.size();
            mb.quad(a[i], a[j], b[j], b[i], s);
        }
    };
    MeshBuilder frame, trim, face;
    const auto out0 = loop(hx + rim, hz + rim, 0.16f, 0.0f), out1 = loop(hx + rim, hz + rim, 0.16f, high);
    const auto in0 = loop(hx - wide - rim, hz - wide - rim, 0.07f, 0.0f), in1 = loop(hx - wide - rim, hz - wide - rim, 0.07f, high);
    const auto face0 = loop(hx, hz, 0.14f, 0.006f), face1 = loop(hx - wide, hz - wide, 0.08f, 0.006f);
    band(frame, out0, out1, kBlackMetal);
    band(frame, out1, in1, kBlackMetal);
    band(frame, in1, in0, kBlackMetal);
    band(trim, out0, face0, kBlackMetal);
    band(trim, in0, face1, kBlackMetal);
    band(face, face0, face1, kShine);
    rods(frame, hx - 0.10f, hz - 0.25f, c.y + high, kChrome);
    add(frame, {}, 0.0f, true);
    add(trim, {}, 0.0f, true);
    add(face, {}, 1.4f, true, false, light.canopyRadiance);
}

// ------------------------------------------------------------------------------------------- the loft
void ClubScene::Builder::loft() {
    MeshBuilder ground, bricks, city, frame, eight, shot, name, pipes, seats, cushions, dark;
    floor(ground, kW, kL, 0.0f, {{200, 198, 210, 255}, 0.24f, 0.0f}, 3.0f);
    add(ground, art(Art::Concrete));
    MeshBuilder carpet;
    carpet.quad({-1.95f, y0 + 0.006f, 2.9f}, {1.95f, y0 + 0.006f, 2.9f}, {1.95f, y0 + 0.006f, -2.9f}, {-1.95f, y0 + 0.006f, -2.9f}, {{34, 28, 48, 255}, 0.97f, 0.0f});
    add(carpet);
    for (const Wall& w : walls()) w.sheet(bricks, -w.half(), w.half(), 0.0f, kH, 0.0f, {{225, 215, 220, 255}, 0.86f, 0.0f}, {0, kH / 0.6f}, {2.0f * w.half(), 0});
    add(bricks, art(Art::Brick));
    ceiling({{26, 24, 32, 255}, 0.95f, 0.0f});

    // The city behind black iron at the far end
    const Wall far = wall(Side::Far), near = wall(Side::Near);
    far.sheet(city, -6.2f, 6.2f, 0.55f, 3.96f, 0.03f, kPaint);
    add(city, art(Art::Skyline), 1.25f);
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
    add(eight, art(Art::NeonEight), 2.6f, false, true);
    add(shot, art(Art::NeonShot), 2.6f, false, true);
    add(name, art(Art::NeonName), 2.6f, false, true);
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
    add(ends, art(Art::Columns));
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

void ClubScene::init(PbrShader& shader, const SceneLighting& light, float floorY, int quality, rooms::Room room, TableKind table) {
    shutdown();
    pictures_.now(room);
    Builder b{*this, shader, light, floorY, quality, table};
    b.things.setRoundness(quality >= 2 ? 1.0f : 0.5f);
    b.lights.setRoundness(quality >= 2 ? 1.0f : 0.5f);
    switch (room) {
        case rooms::Room::Plain: b.plain(), b.furnishPlain(); break;
        case rooms::Room::Club: b.club(), b.furnishClub(); break;
        case rooms::Room::Arena: b.arena(); break;
        case rooms::Room::Loft: b.loft(), b.furnishLoft(); break;
        case rooms::Room::Studio: b.studio(), b.furnishStudio(); break;
    }
    b.furnish();
    walls_ = {kW, kL, floorY, kH};
}

void ClubScene::shutdown() {
    for (Part& p : parts_) {
        UnloadMesh(p.mesh);
        if (p.texture.id != 0) UnloadTexture(p.texture);
        p.material.shader = Shader{};
        RL_FREE(p.material.maps);
    }
    parts_.clear();
    board_ = {};
}

void ClubScene::setBoard(const rooms::Picture& picture) {
    const bool fits = board_.id != 0 && board_.width == picture.w && board_.height == picture.h;
    boardPicture_ = picture;
    if (!fits) return;
    UpdateTexture(board_, picture.rgba.data());
    GenTextureMipmaps(&board_);
}

void ClubScene::draw(PbrShader& shader, bool hideLamp) const {
    rlDisableBackfaceCulling();
    shader.setSurfaceOverride(false);
    shader.setClearcoat(0.0f);
    shader.setModel(ShadingModel::Standard);
    shader.setRoom(walls_);
    // Floor and walls are built first: from the back of the list, what stands before them hides them and they cost nothing there
    bool shining = false, polished = false;
    const auto view = std::bit_cast<std::array<float, 16>>(MatrixToFloatV(MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection())));
    for (auto p = parts_.rbegin(); p != parts_.rend(); ++p) {
        if (p->clear || (p->lamp && hideLamp) || (p->box && !mayBeSeen(*p->box, view))) continue;
        const bool shines = p->glow.x + p->glow.y + p->glow.z > 0.0f;
        if (shines) shader.setEmissive(p->glow);
        if (shines != shining) shader.setModel(shines ? ShadingModel::Emissive : ShadingModel::Standard);
        shining = shines;
        if (p->polish > 0.0f || polished) shader.setSurfaceOverride(p->polish > 0.0f, p->polish);
        polished = p->polish > 0.0f;
        DrawMesh(p->mesh, p->material, MatrixIdentity());
    }
    if (polished) shader.setSurfaceOverride(false);
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (const Part& p : parts_) { // They lie over the rest
        if (!p.clear || (p.lamp && hideLamp)) continue;
        shader.setSheer(p.glow);
        DrawMesh(p.mesh, p.material, MatrixIdentity());
    }
    rlEnableDepthMask();
    shader.setRoom({});
    shader.setModel(ShadingModel::Standard);
    rlEnableBackfaceCulling();
}

} // namespace snooker::renderer
