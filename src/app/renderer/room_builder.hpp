#pragma once

// How a room is put together. Only for club_scene.cpp, which builds the rooms, and room_furniture.cpp, which fills them.

#include "app/renderer/club_scene.hpp"
#include "app/rooms/room_art.hpp"
#include "app/rooms/room_shade.hpp"

#include <raymath.h>

#include <array>
#include <cmath>
#include <vector>

namespace snooker::renderer {

inline constexpr float kW = 7.5f, kL = 9.0f, kH = 4.6f; // Half width, half length and height of every room
inline const Surface kPaint{{255, 255, 255, 255}, 0.9f, 0.0f}, kShine{{255, 255, 255, 255}, 0.5f, 0.0f};
inline const Surface kBlackMetal{{22, 22, 25, 255}, 0.5f, 0.0f}, kBrass{{205, 160, 84, 255}, 0.3f, 1.0f}, kChrome{{170, 170, 176, 255}, 0.2f, 1.0f};
inline const Surface kWalnut{{70, 40, 22, 255}, 0.45f, 0.0f};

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


// A room is a list of parts: what is matte or polished, what shines by itself, and what hangs over the table.
struct ClubScene::Builder {
    ClubScene& scene;
    PbrShader& shader;
    const SceneLighting& light;
    float y0;
    int quality;
    TableKind table = TableKind::Chinese;

    Wall wall(Side s) const { return {s, y0}; }
    std::array<Wall, 4> walls() const { return {wall(Side::Far), wall(Side::Near), wall(Side::Left), wall(Side::Right)}; }

    void add(const MeshBuilder& mb, Texture2D texture = {}, float glow = 0.0f, bool lamp = false, bool clear = false, Vector3 tint = {1, 1, 1}) {
        if (mb.empty()) return;
        Part p;
        p.mesh = mb.upload();
        p.material = clear ? shader.sheerMaterial() : shader.material();
        p.texture = texture;
        if (texture.id != 0) p.material.maps[MATERIAL_MAP_DIFFUSE].texture = texture;
        p.glow = Vector3Scale(tint, glow);
        p.lamp = lamp;
        p.clear = clear;
        scene.parts_.push_back(p);
    }
    static Texture2D picture(const cues::Picture& p, bool repeat);
    Texture2D art(rooms::Art a) const {
        const cues::Picture& p = scene.pictures_.get(a);
        return picture(quality < 1 ? rooms::half(p) : p, !rooms::clear(a)); // Like everything solid: PbrShader::material
    }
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

    // The furniture: kept until `furnish` draws it all at once, with the shadows under it and the light on the walls
    MeshBuilder things{}, lights{};
    std::vector<rooms::Footprint> feet{};
    struct Pool {
        MeshBuilder mesh;
        Vector3 colour;
    };
    std::vector<Pool> pools{};
    void shadow(float x, float z, float halfX, float halfZ, float soft = 0.22f, float depth = 0.62f, bool round = false) { feet.push_back({x, z, halfX, halfZ, soft, depth, round}); }
    void wash(const Wall& w, float u, float y, float halfWide, float halfHigh, Vector3 colour); // Light on a wall
    void washFloor(float x, float z, float halfX, float halfZ, Vector3 colour, float up = 0.010f);
    void pillar(float x, float z, float up, const std::vector<Vector2>& profile, const Surface& s, int round = 24) { things.lathe({x, y0 + up, z}, profile, round, s); }
    void ball(MeshBuilder& mb, Vector3 at, float r, const Surface& s, float from = -1.0f, float to = 1.0f) const; // From one height to another, as shares of r
    void armchair(float x, float z, float yaw, const Surface& cover, const Surface& wood);
    void chair(float x, float z, float yaw, const Surface& cover);
    void roundTable(float x, float z, float high, float r, const Surface& top, const Surface& foot);
    void glass(float x, float up, float z, const Surface& drink);
    void plant(float x, float z, float high, const Surface& pot);
    void cueRack(const Wall& w, float u, const Surface& wood);
    void otherTable(float x, float z, const Surface& wood, Vector3 cloth, Vector3 lamp, bool hanging); // For other players
    void furnish(float floorUp = 0.008f);
    void furnishPlain();
    void furnishClub();
    void furnishLoft();
    void furnishStudio();
    void plain();
    void club();
    void arena();
    void loft();
    void studio();
    void shades();
    void ring();
    void show(const RoomModelPart& part, Texture2D picture = {}, float across = 1.0f, float polish = 0.0f, float gain = 1.0f);
    void tubes();
    void panel(const Surface& metal, const Surface& trim);
};

} // namespace snooker::renderer
