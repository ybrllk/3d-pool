#pragma once

#include "app/career/looks.hpp"
#include "app/renderer/pbr_shader.hpp"
#include "core/physics_solver.hpp"
#include "core/types.hpp"

#include <raylib.h>

namespace snooker::renderer {

enum class AimAssist : int { Full = 0, Short = 1, Off = 2 };

struct CuePose {
    double aimYaw = 0.0;       // Core convention: 0 = -Z, + = right
    double elevationDeg = 3.0;
    double tipOffsetX = 0.0;   // In ball radii
    double tipOffsetY = 0.0;
    double pullBack = 0.0;     // Metres the tip is drawn back from the ball
};

// Tournament two-piece cue (maple shaft, ebony forearm, linen wrap, gold rings) and the
// aim-assist overlays (ghost ball, aim line, object-ball path, cue-ball tangent).
class CueRenderer {
public:
    void init(PbrShader& shader, int quality, const career::CueLook& look);
    void shutdown();

    void drawCue(PbrShader& shader, const Vec3& cueBallPos, double ballRadius, const CuePose& pose) const;

    // Unlit overlays drawn with raylib's default shader (call inside BeginMode3D).
    static void drawAimAssist(const AimPreview& preview, double aimYaw, double ballRadius, AimAssist mode,
                              Color tint = Color{255, 255, 255, 200});
    // Soft ring on the cloth (ball-in-hand placement, selection highlight).
    static void drawGroundRing(const Vec3& pos, double radius, Color color);
    // Chinese 9-ball: the area behind the head string the break is played from.
    static void drawBreakBox(float halfX, float z0, float z1);
    // Training: the circle the white should stop in.
    static void drawTargetCircle(const Vec3& centre, float radius);
    // Called pocket: a pulsing gold ring on the mouth and a marker hovering over it.
    static void drawPocketCall(const Vec3& mouth, float radius, float timeSeconds);

private:
    Mesh mesh_{};
    Material material_{};
    bool loaded_ = false;
};

} // namespace snooker::renderer
