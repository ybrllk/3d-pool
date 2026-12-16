#include "app/renderer/cue_renderer.hpp"

#include <cmath>

namespace snooker::renderer {

namespace {
constexpr double kPi = 3.14159265358979323846;
} // namespace

void CueRenderer::drawCue(const TableState& state, double aimYaw, double elevationDeg,
                          double tipOffsetX, double tipOffsetY, double pullBackMeters,
                          bool visible) const {
    if (!visible) return;
    const auto& cue = state.cueBall();
    if (!cue.inTable || cue.pocketed) return;

    const double R = 0.02625;
    const double theta = elevationDeg * (kPi / 180.0);

    // Forward aim direction & right vector
    const Vec3 aimDir{std::sin(aimYaw), 0.0, -std::cos(aimYaw)};
    const Vec3 right{std::cos(aimYaw), 0.0, std::sin(aimYaw)};
    const Vec3 up{0.0, 1.0, 0.0};

    // Axis going BACKWARD along cue shaft (rises with elevation angle)
    const Vec3 shaftDir = (-aimDir) * std::cos(theta) + up * std::sin(theta);

    // Tip position sits just behind cue ball surface + pullBackMeters + lateral/vertical tip offset
    const double tipGap = R + 0.012 + pullBackMeters;
    const Vec3 tipPos = cue.pos + shaftDir * tipGap +
                        right * (tipOffsetX * R * 0.85) +
                        up * (tipOffsetY * R * 0.85);

    auto toV3 = [](const Vec3& v) {
        return Vector3{static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
    };

    // Snooker cue total length ~1.45 m:
    // 0.000..0.008 m: Blue chalked leather tip
    // 0.008..0.018 m: Brass ferrule (9.5 mm snooker ferrule)
    // 0.018..1.020 m: Tapered ash wood shaft
    // 1.020..1.450 m: Ebony spliced butt with brass butt badge
    const Vec3 p0 = tipPos;
    const Vec3 p1 = tipPos + shaftDir * 0.008;
    const Vec3 p2 = tipPos + shaftDir * 0.018;
    const Vec3 p3 = tipPos + shaftDir * 1.020;
    const Vec3 p4 = tipPos + shaftDir * 1.450;

    DrawCylinderEx(toV3(p0), toV3(p1), 0.0046f, 0.0048f, 10, Color{48, 128, 198, 255}); // Chalked tip
    DrawCylinderEx(toV3(p1), toV3(p2), 0.0048f, 0.0050f, 10, Color{208, 174, 78, 255}); // Brass ferrule
    DrawCylinderEx(toV3(p2), toV3(p3), 0.0050f, 0.0122f, 12, Color{226, 196, 146, 255}); // Ash shaft
    DrawCylinderEx(toV3(p3), toV3(p4), 0.0122f, 0.0155f, 12, Color{36, 24, 18, 255});    // Ebony butt
}

void CueRenderer::drawAimAssist(const TableState& state, const AimPreview& preview,
                                double aimYaw, app::AimAssistMode mode, double ballRadius) const {
    if (mode == app::AimAssistMode::Pro) return;
    const auto& cue = state.cueBall();
    if (!cue.inTable || cue.pocketed) return;

    const float lineY = static_cast<float>(ballRadius);
    const Vec2 dir{std::sin(aimYaw), -std::cos(aimYaw)};

    if (mode == app::AimAssistMode::Amateur) {
        // Short cue alignment line only (0.65 m forward, capped at first impact)
        double len = std::min(0.65, preview.distance);
        Vec2 end = preview.cueStart + dir * len;
        DrawLine3D(
            {static_cast<float>(preview.cueStart.x), lineY, static_cast<float>(preview.cueStart.z)},
            {static_cast<float>(end.x), lineY, static_cast<float>(end.z)},
            Color{245, 242, 220, 170}
        );
        return;
    }

    // Full Assist: main aim ray -> translucent ghost ball -> object-ball path + cue tangent line
    Vector3 pStart{static_cast<float>(preview.cueStart.x), lineY, static_cast<float>(preview.cueStart.z)};
    Vector3 pGhost{static_cast<float>(preview.ghostCenter.x), lineY, static_cast<float>(preview.ghostCenter.z)};
    DrawLine3D(pStart, pGhost, Color{248, 245, 224, 195});

    if (preview.hitBall) {
        // Translucent ghost-ball ring & sphere
        DrawSphereWires(pGhost, static_cast<float>(ballRadius), 8, 12, Color{250, 245, 210, 130});

        // Object ball predicted travel direction (warm gold line, 0.48 m)
        const auto& obj = state.balls[preview.hitBallId];
        Vector3 objStart{static_cast<float>(obj.pos.x), lineY, static_cast<float>(obj.pos.z)};
        Vector3 objEnd{
            static_cast<float>(obj.pos.x + preview.objectTargetDir.x * 0.48),
            lineY,
            static_cast<float>(obj.pos.z + preview.objectTargetDir.z * 0.48)
        };
        DrawLine3D(objStart, objEnd, Color{245, 206, 86, 220});

        // Cue ball 90-degree stun tangent line (subtle cool ivory, 0.24 m)
        Vector3 cueTangEnd{
            static_cast<float>(preview.ghostCenter.x + preview.cueTangentDir.x * 0.24),
            lineY,
            static_cast<float>(preview.ghostCenter.z + preview.cueTangentDir.z * 0.24)
        };
        DrawLine3D(pGhost, cueTangEnd, Color{190, 224, 245, 165});
    } else if (preview.hitCushion) {
        DrawSphereWires(pGhost, static_cast<float>(ballRadius * 0.65), 6, 8, Color{230, 220, 180, 120});
    }
}

} // namespace snooker::renderer
