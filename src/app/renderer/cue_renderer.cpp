#include "app/renderer/cue_renderer.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>

namespace snooker::renderer {

namespace {
constexpr double kPi = 3.14159265358979323846;
} // namespace

void CueRenderer::init(const ClubLitShader& litShader) {
    if (initialized_) return;
    unitCyl_ = LoadModelFromMesh(GenMeshCylinder(1.0f, 1.0f, 12));
    unitCyl_.materials[0].shader = litShader.shader();
    initialized_ = true;
}

void CueRenderer::shutdown() {
    if (!initialized_) return;
    UnloadModel(unitCyl_);
    initialized_ = false;
}

void CueRenderer::drawLitSegment(const ClubLitShader& lit, Vector3 a, Vector3 b, float radius,
                                 Color color, float roughness, float metallic, int matType) const {
    Vector3 diff = Vector3Subtract(b, a);
    float len = Vector3Length(diff);
    if (len < 1e-5f) return;

    Vector3 dir = Vector3Scale(diff, 1.0f / len);
    Vector3 up{0.0f, 1.0f, 0.0f};
    Quaternion rot = QuaternionFromVector3ToVector3(up, dir);

    Matrix sMat = MatrixScale(radius, len, radius);
    Matrix rMat = QuaternionToMatrix(rot);
    Matrix tMat = MatrixTranslate(a.x, a.y, a.z);
    Matrix mat = MatrixMultiply(MatrixMultiply(sMat, rMat), tMat);

    lit.setMaterial(color, roughness, metallic, matType);
    Model m = unitCyl_;
    m.transform = mat;
    DrawModel(m, {0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
}

void CueRenderer::drawCue(const TableState& state, const ClubLitShader& litShader,
                          double aimYaw, double elevationDeg,
                          double tipOffsetX, double tipOffsetY, double pullBackMeters,
                          bool visible) const {
    if (!visible || !initialized_) return;
    const auto& cue = state.cueBall();
    if (!cue.inTable || cue.pocketed) return;

    const double R = 0.02625;
    const double theta = elevationDeg * (kPi / 180.0);

    const Vec3 aimDir{std::sin(aimYaw), 0.0, -std::cos(aimYaw)};
    const Vec3 right{std::cos(aimYaw), 0.0, std::sin(aimYaw)};
    const Vec3 up{0.0, 1.0, 0.0};

    // Axis going BACKWARD along cue shaft (rises with elevation angle)
    const Vec3 shaftDir = (-aimDir) * std::cos(theta) + up * std::sin(theta);

    const double tipGap = R + 0.012 + pullBackMeters;
    const Vec3 tipPos = cue.pos + shaftDir * tipGap +
                        right * (tipOffsetX * R * 0.85) +
                        up * (tipOffsetY * R * 0.85);

    auto toV3 = [](const Vec3& v) {
        return Vector3{static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
    };

    // Slender, authentic 1.45 m snooker cue built from smoothly tapered lit segments
    const Vec3 pTip  = tipPos;
    const Vec3 pFer  = tipPos + shaftDir * 0.008;
    const Vec3 pSh1  = tipPos + shaftDir * 0.018;
    const Vec3 pSh2  = tipPos + shaftDir * 0.380;
    const Vec3 pSh3  = tipPos + shaftDir * 0.780;
    const Vec3 pButt = tipPos + shaftDir * 1.040;
    const Vec3 pEnd  = tipPos + shaftDir * 1.440;

    drawLitSegment(litShader, toV3(pTip),  toV3(pFer),  0.0046f, Color{42, 128, 206, 255}, 0.85f, 0.0f, 0); // Blue chalked tip
    drawLitSegment(litShader, toV3(pFer),  toV3(pSh1),  0.0048f, Color{220, 182, 84, 255}, 0.20f, 0.88f, 3); // Brass ferrule
    drawLitSegment(litShader, toV3(pSh1),  toV3(pSh2),  0.0062f, Color{232, 204, 152, 255}, 0.35f, 0.02f, 4); // Upper ash shaft
    drawLitSegment(litShader, toV3(pSh2),  toV3(pSh3),  0.0085f, Color{224, 194, 140, 255}, 0.35f, 0.02f, 4); // Mid ash shaft
    drawLitSegment(litShader, toV3(pSh3),  toV3(pButt), 0.0108f, Color{216, 184, 130, 255}, 0.35f, 0.02f, 4); // Lower ash shaft
    drawLitSegment(litShader, toV3(pButt), toV3(pEnd),  0.0132f, Color{34, 22, 16, 255},    0.26f, 0.05f, 2); // Ebony butt
}

void CueRenderer::drawAimAssist(const TableState& state, const AimPreview& preview,
                                double aimYaw, app::AimAssistMode mode, double ballRadius) const {
    if (mode == app::AimAssistMode::Pro) return;
    const auto& cue = state.cueBall();
    if (!cue.inTable || cue.pocketed) return;

    const float lineY = static_cast<float>(ballRadius);
    const float slateY = 0.003f;
    const Vec2 dir{std::sin(aimYaw), -std::cos(aimYaw)};

    if (mode == app::AimAssistMode::Amateur) {
        double len = std::min(0.75, preview.distance);
        Vec2 end = preview.cueStart + dir * len;
        DrawLine3D(
            {static_cast<float>(preview.cueStart.x), lineY, static_cast<float>(preview.cueStart.z)},
            {static_cast<float>(end.x), lineY, static_cast<float>(end.z)},
            Color{250, 246, 224, 195}
        );
        return;
    }

    // Full Assist: main aim ray -> crisp ghost ball ring -> vivid gold object-ball path + cue tangent line
    Vector3 pStart{static_cast<float>(preview.cueStart.x), lineY, static_cast<float>(preview.cueStart.z)};
    Vector3 pGhost{static_cast<float>(preview.ghostCenter.x), lineY, static_cast<float>(preview.ghostCenter.z)};
    DrawLine3D(pStart, pGhost, Color{252, 248, 228, 215});

    if (preview.hitBall) {
        // Crisp ghost circle on the slate + light wireframe ghost ball
        DrawCircle3D(
            {static_cast<float>(preview.ghostCenter.x), slateY, static_cast<float>(preview.ghostCenter.z)},
            static_cast<float>(ballRadius), {1.0f, 0.0f, 0.0f}, 90.0f, Color{255, 250, 218, 225}
        );
        DrawSphereWires(pGhost, static_cast<float>(ballRadius), 8, 12, Color{255, 250, 220, 120});

        // Object ball predicted travel direction (bright gold line, 0.65 m so pocket alignment is crystal clear)
        const auto& obj = state.balls[preview.hitBallId];
        Vector3 objStart{static_cast<float>(obj.pos.x), lineY, static_cast<float>(obj.pos.z)};
        Vector3 objEnd{
            static_cast<float>(obj.pos.x + preview.objectTargetDir.x * 0.65),
            lineY,
            static_cast<float>(obj.pos.z + preview.objectTargetDir.z * 0.65)
        };
        DrawLine3D(objStart, objEnd, Color{255, 216, 78, 240});

        // Cue ball 90-degree stun tangent line (cool ivory, 0.28 m)
        Vector3 cueTangEnd{
            static_cast<float>(preview.ghostCenter.x + preview.cueTangentDir.x * 0.28),
            lineY,
            static_cast<float>(preview.ghostCenter.z + preview.cueTangentDir.z * 0.28)
        };
        DrawLine3D(pGhost, cueTangEnd, Color{196, 232, 255, 190});
    } else if (preview.hitCushion) {
        DrawCircle3D(
            {static_cast<float>(preview.ghostCenter.x), slateY, static_cast<float>(preview.ghostCenter.z)},
            static_cast<float>(ballRadius * 0.75), {1.0f, 0.0f, 0.0f}, 90.0f, Color{240, 230, 190, 185}
        );
    }
}

} // namespace snooker::renderer
