#pragma once

#include "app/app_settings.hpp"
#include "app/renderer/club_shader.hpp"
#include "core/physics_solver.hpp"
#include "core/types.hpp"

#include <raylib.h>

namespace snooker::renderer {

// Renders the lit spliced ash snooker cue stick + crisp configurable Aim Assist overlays
class CueRenderer {
public:
    void init(const ClubLitShader& litShader);
    void shutdown();

    void drawCue(const TableState& state, const ClubLitShader& litShader,
                 double aimYaw, double elevationDeg,
                 double tipOffsetX, double tipOffsetY, double pullBackMeters,
                 bool visible) const;

    void drawAimAssist(const TableState& state, const AimPreview& preview,
                       double aimYaw, app::AimAssistMode mode, double ballRadius) const;

private:
    Model unitCyl_{};
    bool initialized_ = false;

    void drawLitSegment(const ClubLitShader& lit, Vector3 a, Vector3 b, float radius,
                        Color color, float roughness, float metallic, int matType) const;
};

} // namespace snooker::renderer
