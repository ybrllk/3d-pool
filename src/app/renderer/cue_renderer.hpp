#pragma once

#include "app/app_settings.hpp"
#include "core/physics_solver.hpp"
#include "core/types.hpp"

#include <raylib.h>

namespace snooker::renderer {

// Renders the traditional spliced ash snooker cue stick + configurable Aim Assist overlays
class CueRenderer {
public:
    void drawCue(const TableState& state, double aimYaw, double elevationDeg,
                 double tipOffsetX, double tipOffsetY, double pullBackMeters,
                 bool visible) const;

    void drawAimAssist(const TableState& state, const AimPreview& preview,
                       double aimYaw, app::AimAssistMode mode, double ballRadius) const;
};

} // namespace snooker::renderer
