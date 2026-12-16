#pragma once

#include <cstdint>

namespace snooker::app {

enum class AimAssistMode : uint8_t {
    FullAssist = 0, // Ghost ball + object-ball direction line + cue tangent line
    Amateur = 1,    // Short cue-alignment line only
    Pro = 2         // No aiming line at all (pure sight down the cue)
};

enum class GraphicsQuality : uint8_t {
    Low = 0,    // Minimal room detail, low sphere tessellation (ultra potato PC)
    Medium = 1, // Balanced club lighting & sphere detail
    High = 2    // Crisp spheres, rich baize weave & club trim
};

enum class FpsCapMode : uint8_t {
    VSync = 0,
    Cap60 = 1,
    Cap120 = 2,
    Cap144 = 3,
    Uncapped = 4
};

struct AppSettings {
    AimAssistMode aimAssist = AimAssistMode::FullAssist;
    bool proFreeStroke = false;         // false = aim-locked during stroke (default)
    float strokeSensitivity = 1.0f;     // 0.4 .. 2.5 (raise for short laptop touchpads)
    float aimSensitivity = 1.0f;        // 0.3 .. 2.0
    float microAimStepDeg = 0.08f;      // Scroll wheel / Arrow key micro-aim step in degrees
    GraphicsQuality quality = GraphicsQuality::Medium;
    FpsCapMode fpsCap = FpsCapMode::Cap120;
    bool showFpsCounter = true;
};

} // namespace snooker::app
