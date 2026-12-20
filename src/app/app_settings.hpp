#pragma once

#include "core/ruleset_types.hpp"

#include <cstdint>

namespace snooker::app {

enum class GraphicsQuality : uint8_t { Low = 0, Medium = 1, High = 2, Ultra = 3 };
enum class AimAssistMode : uint8_t { Full = 0, Short = 1, Off = 2 };
enum class StrokeStyle : uint8_t { PullBackRelease = 0, VelocityPushThrough = 1 };
enum class DisplayMode : uint8_t { Windowed = 0, BorderlessFullscreen = 1 };
enum class FpsCapMode : uint8_t { VSync = 0, Cap60 = 1, Cap120 = 2, Cap144 = 3, Uncapped = 4 };

// Derived rendering parameters for a quality preset.
struct QualityPreset {
    int level = 2;            // 0..3 passed to the shader and mesh builders
    bool msaa = true;         // Requested at window creation
    bool hdrBloom = false;    // Ultra: RGBA16F + bloom + FXAA
    int ballTextureSize = 1024;
};

constexpr QualityPreset presetFor(GraphicsQuality q) {
    switch (q) {
        case GraphicsQuality::Low: return {0, false, false, 512};
        case GraphicsQuality::Medium: return {1, true, false, 512};
        case GraphicsQuality::High: return {2, true, false, 1024};
        case GraphicsQuality::Ultra: return {3, true, true, 1024};
    }
    return {};
}

constexpr const char* qualityName(GraphicsQuality q) {
    switch (q) {
        case GraphicsQuality::Low: return "Low";
        case GraphicsQuality::Medium: return "Medium";
        case GraphicsQuality::High: return "High";
        case GraphicsQuality::Ultra: return "Ultra";
    }
    return "High";
}

struct AppSettings {
    // Graphics
    GraphicsQuality quality = GraphicsQuality::High;
    DisplayMode display = DisplayMode::Windowed;
    FpsCapMode fpsCap = FpsCapMode::VSync;
    bool showFps = false;
    // Aiming & stroke
    AimAssistMode aimAssist = AimAssistMode::Full;
    StrokeStyle stroke = StrokeStyle::PullBackRelease;
    float strokeSensitivity = 1.0f;  // 0.4 .. 2.5 (raise for short touchpads)
    float aimSensitivity = 1.0f;     // 0.3 .. 2.0
    float microAimStepDeg = 0.05f;   // Scroll / arrow micro-aim step
    float precisionFactor = 0.15f;   // Shift-held aim multiplier
    // Camera
    float cameraDamping = 10.0f;     // Exponential damping rate (1/s)
    float fieldOfView = 45.0f;
    int defaultCamera = 0;           // CameraMode at the start of a turn (0 Cue Aim .. 3 Shot Follow)
    bool shotOverview = true;        // Cue Aim: pull back over the table while the balls run
    bool ballTrails = true;          // Fading lines on the cloth showing where each ball went
    // Audio
    bool muted = false;
    float masterVolume = 0.8f;
    // Match defaults
    bool shotClock = false;
    int aiLevel = 1;                 // 0 Easy, 1 Medium, 2 Pro
    bool snooker12ft = false;        // WPBSA 12-ft table for Snooker (JOY Q8 9-ft otherwise)
    PocketSize pockets = PocketSize::Standard; // Pro is the tight 85 mm tournament cut
};

} // namespace snooker::app
