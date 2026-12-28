#pragma once

#include "app/card/card_items.hpp"
#include "app/cues/cue_styles.hpp"
#include "app/rooms/room_choice.hpp"
#include "app/text/language.hpp"
#include "core/ruleset_types.hpp"

#include <cstdint>
#include <string>

namespace snooker::app {

enum class GraphicsQuality : uint8_t { Low = 0, Medium = 1, High = 2, Ultra = 3 };
enum class AimAssistMode : uint8_t { Full = 0, Short = 1, Off = 2 };
enum class StrokeStyle : uint8_t { PullBackRelease = 0, VelocityPushThrough = 1 };
enum class DisplayMode : uint8_t { Windowed = 0, BorderlessFullscreen = 1 };
enum class FpsCapMode : uint8_t { VSync = 0, Cap60 = 1, Cap120 = 2, Cap144 = 3, Uncapped = 4 };

// Derived rendering parameters for a quality preset.
struct QualityPreset {
    int level = 2;            // 0..3 passed to the shader and mesh builders
    int samples = 4;          // Edge smoothing (MSAA) of the 3D scene; 0 = off
    float renderScale = 1.0f; // 3D scene size relative to the window; menus and HUD stay sharp
    bool hdrBloom = false;    // Ultra: RGBA16F + bloom + FXAA
    int ballTextureSize = 1024;
};

constexpr QualityPreset presetFor(GraphicsQuality q) {
    switch (q) {
        case GraphicsQuality::Low: return {0, 0, 0.75f, false, 512};
        case GraphicsQuality::Medium: return {1, 4, 1.0f, false, 512};
        case GraphicsQuality::High: return {2, 4, 1.0f, false, 1024};
        case GraphicsQuality::Ultra: return {3, 4, 1.0f, true, 1024};
    }
    return {};
}

struct SceneSize {
    int width = 0;
    int height = 0;
};
// Pixels the 3D scene is drawn with for a window of w x h.
constexpr SceneSize sceneSize(const QualityPreset& p, int w, int h) {
    const auto scaled = [&](int v) {
        const int n = static_cast<int>(static_cast<float>(v) * p.renderScale + 0.5f);
        return n < 1 ? 1 : n;
    };
    return {scaled(w), scaled(h)};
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
    text::LanguageChoice language = text::LanguageChoice::System; // Until the player picks one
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
    float padAimSpeed = 1.0f;        // 0.3 .. 2.0, controller stick
    bool vibration = true;           // The controller is felt on the player's own shots
    float microAimStepDeg = 0.05f;   // Scroll / arrow micro-aim step
    float precisionFactor = 0.15f;   // Shift-held aim multiplier
    bool miscues = true;             // The tip can slip; off keeps it inside the safe circle
    // Camera
    float cameraDamping = 10.0f;     // Exponential damping rate (1/s)
    float fieldOfView = 45.0f;
    int defaultCamera = 0;           // CameraMode at the start of a turn (0 Cue Aim .. 3 Shot Follow)
    bool tvCamera = true;            // Cue Aim: a shot and an opponent's turn are seen from a TV camera
    bool shotOverview = true;        // Without it: pull back over the table while the balls run
    bool winReplay = true;           // A rack won with a pot shows that shot again
    bool ballTrails = true;          // Fading lines on the cloth showing where each ball went
    // Looks; one that is not the player's (yet) shows as the first
    int cloth = 0;        // career/looks.hpp
    rooms::Choices rooms{}; // For each kind of match; empty: the usual one
    cues::CueSet cues{};  // cues/cue_rack.hpp
    card::Look card{};    // card/card_items.hpp
    bool animations = true; // The opening, and how screens and panels come and go; off, everything is there at once
    bool entrances = true; // The card moves before a match and at a win
    bool trainingOffered = false;    // The home screen's "New here?" card has had its answer
    // Audio
    bool muted = false;
    float masterVolume = 0.8f;
    float roomVolume = 0.0f;         // The people and the air of the room; 0 is off, until the owner of the game has heard them
    float musicVolume = 0.0f;        // Likewise
    // Match defaults
    bool shotClock = false;
    int aiLevel = 1;                 // 0 Easy, 1 Medium, 2 Pro
    PocketSize pockets = PocketSize::Standard; // Pro is the tight 85 mm tournament cut
    bool americanEight = false;      // 8-Ball by the American rules
    bool chineseNine = false;        // 9-Ball by the Chinese tournament rules
    bool lag = true;                 // A lag decides who breaks first; off: a coin
    int targetPoints = 30;           // ... first to 20, 30, 50 or 100
    // Online
    std::string onlineName;          // Shown to a friend; empty: "Player"
    std::string onlineServer;        // host:port of a room server of one's own (online_server.hpp)
    bool onlineClock = true;         // A shot clock in the rooms the player makes
};

} // namespace snooker::app
