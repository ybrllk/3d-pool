#include "app/renderer/cue_renderer.hpp"

#include "app/renderer/mesh_builder.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>

namespace snooker::renderer {

namespace {

struct Section {
    float y0, y1, r0, r1;
    Surface s;
};

constexpr float kCueLength = 1.47f;

void ribbon(Vector3 a, Vector3 b, float halfW, Color c) {
    const Vector3 d = Vector3Subtract(b, a);
    const float len = Vector3Length(d);
    if (len < 1e-5f) return;
    const Vector3 side = Vector3Scale(Vector3Normalize(Vector3CrossProduct(d, {0, 1, 0})), halfW);
    const Vector3 a0 = Vector3Subtract(a, side), a1 = Vector3Add(a, side);
    const Vector3 b0 = Vector3Subtract(b, side), b1 = Vector3Add(b, side);
    DrawTriangle3D(a0, b1, b0, c);
    DrawTriangle3D(a0, a1, b1, c);
    DrawTriangle3D(a0, b0, b1, c); // both windings: visible from any camera
    DrawTriangle3D(a0, b1, a1, c);
}

void dashedRibbon(Vector3 a, Vector3 b, float halfW, float dash, Color c) {
    const float len = Vector3Distance(a, b);
    const Vector3 dir = Vector3Normalize(Vector3Subtract(b, a));
    for (float t = 0.0f; t < len; t += dash * 2.0f) {
        ribbon(Vector3Add(a, Vector3Scale(dir, t)), Vector3Add(a, Vector3Scale(dir, std::min(len, t + dash))), halfW, c);
    }
}

} // namespace

void CueRenderer::init(PbrShader& shader, int quality, const career::CueLook& look) {
    shutdown();
    const auto solid = [](const career::Rgb& c) { return Color{c.r, c.g, c.b, 255}; };
    const int seg = quality >= 2 ? 32 : 16;
    const Surface chalk{{58, 96, 158, 255}, 0.95f, 0.0f};
    const Surface ivory{{238, 232, 216, 255}, 0.28f, 0.0f};
    const Surface shaft{solid(look.shaft), 0.32f, 0.0f};
    const Surface steel{{205, 205, 212, 255}, 0.18f, 1.0f};
    const Surface forearm{solid(look.forearm), look.metalForearm ? 0.30f : 0.22f, look.metalForearm ? 1.0f : 0.0f};
    const Surface rings{solid(look.rings), 0.24f, 1.0f};
    const Surface wrap{solid(look.wrap), 0.88f, 0.0f};
    const Surface rubber{{12, 12, 12, 255}, 0.9f, 0.0f};
    const Section sections[] = {
        {0.000f, 0.011f, 0.0063f, 0.0064f, chalk}, {0.011f, 0.036f, 0.0065f, 0.0065f, ivory},
        {0.036f, 0.740f, 0.0065f, 0.0104f, shaft}, {0.740f, 0.757f, 0.0110f, 0.0110f, steel},
        {0.757f, 1.020f, 0.0110f, 0.0124f, forearm}, {1.020f, 1.027f, 0.0126f, 0.0126f, rings},
        {1.027f, 1.268f, 0.0127f, 0.0127f, wrap}, {1.268f, 1.275f, 0.0128f, 0.0128f, rings},
        {1.275f, 1.380f, 0.0128f, 0.0138f, forearm}, {1.380f, 1.388f, 0.0139f, 0.0139f, rings},
        {1.388f, 1.455f, 0.0139f, 0.0145f, forearm}, {1.455f, 1.470f, 0.0142f, 0.0138f, rubber},
    };
    MeshBuilder mb;
    const Vector3 o{0, 0, 0};
    for (const auto& s : sections) mb.lathe(o, {{s.r0, s.y0}, {s.r1, s.y1}}, seg, s.s);
    mb.lathe(o, {{0.0f, 0.0f}, {0.0063f, 0.0f}}, seg, chalk);
    mb.lathe(o, {{0.0138f, kCueLength}, {0.0f, kCueLength}}, seg, rubber);
    mesh_ = mb.upload();
    material_ = LoadMaterialDefault();
    material_.shader = shader.shader();
    loaded_ = true;
}

void CueRenderer::shutdown() {
    if (!loaded_) return;
    UnloadMesh(mesh_);
    material_.shader = Shader{};
    RL_FREE(material_.maps);
    loaded_ = false;
}

void CueRenderer::drawCue(PbrShader& shader, const Vec3& cueBallPos, double ballRadius, const CuePose& pose) const {
    if (!loaded_) return;
    const float yaw = static_cast<float>(pose.aimYaw);
    const float elev = static_cast<float>(pose.elevationDeg) * DEG2RAD;
    const Vector3 aimFlat{std::sin(yaw), 0.0f, -std::cos(yaw)};
    const Vector3 up{0, 1, 0};
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(aimFlat, up));
    // Cue axis points forward (toward the ball) and down by the elevation angle.
    const Vector3 fwd = Vector3Normalize(Vector3Subtract(Vector3Scale(aimFlat, std::cos(elev)), Vector3Scale(up, std::sin(elev))));
    const Vector3 up2 = Vector3CrossProduct(right, fwd);
    const float R = static_cast<float>(ballRadius);
    const float ox = std::clamp(static_cast<float>(pose.tipOffsetX), -0.8f, 0.8f);
    const float oy = std::clamp(static_cast<float>(pose.tipOffsetY), -0.8f, 0.8f);
    const float depth = std::sqrt(std::max(0.0f, 1.0f - ox * ox - oy * oy));
    const Vector3 C{static_cast<float>(cueBallPos.x), static_cast<float>(cueBallPos.y), static_cast<float>(cueBallPos.z)};
    const Vector3 contact = Vector3Add(C, Vector3Add(Vector3Scale(fwd, -R * depth),
                                                     Vector3Add(Vector3Scale(right, ox * R), Vector3Scale(up2, oy * R))));
    const float gap = 0.006f + static_cast<float>(std::max(0.0, pose.pullBack));
    const Vector3 tip = Vector3Subtract(contact, Vector3Scale(fwd, gap));
    const Vector3 back = Vector3Negate(fwd);
    const Vector3 xAxis = right;
    const Vector3 zAxis = Vector3CrossProduct(xAxis, back);
    Matrix m{};
    m.m0 = xAxis.x; m.m1 = xAxis.y; m.m2 = xAxis.z;
    m.m4 = back.x;  m.m5 = back.y;  m.m6 = back.z;
    m.m8 = zAxis.x; m.m9 = zAxis.y; m.m10 = zAxis.z;
    m.m12 = tip.x;  m.m13 = tip.y;  m.m14 = tip.z;
    m.m15 = 1.0f;
    shader.setModel(ShadingModel::Standard);
    shader.setSurfaceOverride(false);
    shader.setClearcoat(0.6f, 0.08f);
    DrawMesh(mesh_, material_, m);
    shader.setClearcoat(0.0f);
}

void CueRenderer::drawAimAssist(const AimPreview& p, double aimYaw, double ballRadius, AimAssist mode, Color tint) {
    if (mode == AimAssist::Off) return;
    const float y = 0.0015f;
    const float R = static_cast<float>(ballRadius);
    const Vector3 start{static_cast<float>(p.cueStart.x), y, static_cast<float>(p.cueStart.z)};
    const Vector3 dir{std::sin(static_cast<float>(aimYaw)), 0.0f, -std::cos(static_cast<float>(aimYaw))};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    if (mode == AimAssist::Short) {
        dashedRibbon(Vector3Add(start, Vector3Scale(dir, R * 1.1f)), Vector3Add(start, Vector3Scale(dir, 0.42f)), 0.0012f,
                     0.02f, tint);
        rlDrawRenderBatchActive(); // Batched geometry must flush while the depth mask is off
    rlEnableDepthMask();
        return;
    }
    const Vector3 ghost{static_cast<float>(p.ghostCenter.x), y, static_cast<float>(p.ghostCenter.z)};
    ribbon(Vector3Add(start, Vector3Scale(dir, R * 1.05f)), Vector3Subtract(ghost, Vector3Scale(dir, R)), 0.0011f, tint);
    if (p.hitBall) {
        // Ghost ball outline + translucent body
        DrawCircle3D({ghost.x, y, ghost.z}, R, {1, 0, 0}, 90.0f, tint);
        DrawSphereEx({ghost.x, R, ghost.z}, R * 0.995f, 10, 14, Color{255, 255, 255, 38});
        const Vector3 obj{ghost.x + static_cast<float>(p.objectTargetDir.x) * 2.0f * R, y,
                          ghost.z + static_cast<float>(p.objectTargetDir.z) * 2.0f * R};
        const Vector3 objEnd = Vector3Add(obj, Vector3Scale({static_cast<float>(p.objectTargetDir.x), 0,
                                                             static_cast<float>(p.objectTargetDir.z)}, 0.32f));
        ribbon(obj, objEnd, 0.0011f, Color{255, 214, 90, tint.a});
        const Vector3 tanEnd = Vector3Add(ghost, Vector3Scale({static_cast<float>(p.cueTangentDir.x), 0,
                                                               static_cast<float>(p.cueTangentDir.z)}, 0.20f));
        dashedRibbon(ghost, tanEnd, 0.0009f, 0.012f, Color{170, 220, 255, static_cast<unsigned char>(tint.a * 0.8f)});
    } else {
        DrawCircle3D({ghost.x, y, ghost.z}, R, {1, 0, 0}, 90.0f, Color{tint.r, tint.g, tint.b, 120});
    }
    rlDrawRenderBatchActive(); // Batched geometry must flush while the depth mask is off
    rlEnableDepthMask();
}

void CueRenderer::drawGroundRing(const Vec3& pos, double radius, Color color) {
    const Vector3 c{static_cast<float>(pos.x), 0.0012f, static_cast<float>(pos.z)};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (int i = 0; i < 3; ++i) DrawCircle3D(c, static_cast<float>(radius) * (1.08f + 0.04f * i), {1, 0, 0}, 90.0f, color);
    rlDrawRenderBatchActive(); // Batched geometry must flush while the depth mask is off
    rlEnableDepthMask();
}

void CueRenderer::drawBreakBox(float halfX, float z0, float z1) {
    constexpr float y = 0.0010f, w = 0.006f; // m: line width
    const float midZ = 0.5f * (z0 + z1), len = z1 - z0;
    const Color line{255, 206, 96, 230};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    DrawPlane({0.0f, y, midZ}, {2.0f * halfX, len}, Color{255, 206, 96, 34});
    DrawPlane({0.0f, y + 0.0003f, z0}, {2.0f * halfX + w, w}, line);
    DrawPlane({-halfX, y + 0.0003f, midZ}, {w, len}, line);
    DrawPlane({+halfX, y + 0.0003f, midZ}, {w, len}, line);
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

void CueRenderer::drawTargetCircle(const Vec3& centre, float radius) {
    constexpr int kSides = 72;
    constexpr float kStep = 6.2831853f / static_cast<float>(kSides);
    const float x = static_cast<float>(centre.x), z = static_cast<float>(centre.z), y = 0.0010f;
    const auto ring = [&](float inner, float outer, float h, Color col) {
        for (int i = 0; i < kSides; ++i) {
            const float a = kStep * static_cast<float>(i), b = kStep * static_cast<float>(i + 1);
            const Vector3 ia{x + inner * std::sin(a), h, z + inner * std::cos(a)}, ib{x + inner * std::sin(b), h, z + inner * std::cos(b)};
            const Vector3 oa{x + outer * std::sin(a), h, z + outer * std::cos(a)}, ob{x + outer * std::sin(b), h, z + outer * std::cos(b)};
            DrawTriangle3D(ia, oa, ob, col);
            DrawTriangle3D(ia, ob, ib, col);
        }
    };
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    ring(0.0f, radius, y, Color{248, 165, 27, 62});
    ring(radius - 0.004f, radius + 0.003f, y + 0.0003f, Color{248, 165, 27, 235});
    ring(0.0f, 0.006f, y + 0.0003f, Color{248, 165, 27, 235});
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

void CueRenderer::drawPocketCall(const Vec3& mouth, float radius, float t) {
    const float pulse = 0.5f + 0.5f * std::sin(t * 4.0f);
    const Vector3 c{static_cast<float>(mouth.x), static_cast<float>(mouth.y) + 0.0015f, static_cast<float>(mouth.z)};
    const Color gold{255, 206, 96, static_cast<unsigned char>(170 + 70 * pulse)};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (int i = 0; i < 3; ++i)
        DrawCircle3D(c, radius * (1.0f + 0.05f * i + 0.08f * pulse), {1, 0, 0}, 90.0f, gold);
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    // Downward marker hovering over the pocket
    const float bob = 0.012f * std::sin(t * 3.0f);
    const Vector3 tip{c.x, c.y + 0.11f + bob, c.z};
    const Vector3 top{c.x, c.y + 0.17f + bob, c.z};
    DrawCylinderEx(tip, top, 0.0f, 0.022f, 16, Color{255, 206, 96, 235});
    DrawCylinderWiresEx(tip, top, 0.0f, 0.022f, 16, Color{120, 84, 20, 200});
}

} // namespace snooker::renderer
