// M3 renderer preview. Replaced by the full application loop in M5.
#include "app/app_settings.hpp"
#include "app/renderer/scene_renderer.hpp"
#include "core/match_controller.hpp"

#include <raylib.h>

#include <cmath>
#include <cstring>
#include <string>

using namespace snooker;

namespace {

Camera3D viewPreset(const std::string& v, const MatchController& mc) {
    Camera3D c{};
    c.up = {0, 1, 0};
    c.fovy = 40.0f;
    c.projection = CAMERA_PERSPECTIVE;
    const auto& cue = mc.table().cueBall().pos;
    if (v == "cue" || v == "0") {
        c.position = {static_cast<float>(cue.x), 0.30f, static_cast<float>(cue.z) + 0.78f};
        c.target = {static_cast<float>(cue.x), 0.02f, static_cast<float>(cue.z) - 0.9f};
        c.fovy = 42.0f;
    } else if (v == "overhead" || v == "2") {
        c.position = {0.0f, 2.75f, 0.0f};
        c.target = {0.0f, 0.0f, 0.0f};
        c.up = {-1, 0, 0}; // Table length runs across the screen, head end on the right
        c.fovy = 40.0f;
    } else if (v == "pocket") {
        c.position = {0.30f, 0.30f, 0.80f};
        c.target = {0.62f, 0.02f, 1.24f};
        c.fovy = 38.0f;
    } else if (v == "legs") {
        c.position = {2.4f, -0.30f, 2.1f};
        c.target = {0.0f, -0.32f, 0.0f};
        c.fovy = 44.0f;
    } else if (v == "side_elevated") {
        c.position = {2.5f, 1.25f, 0.2f};
        c.target = {0.0f, -0.05f, 0.0f};
    } else { // hero / orbit
        c.position = {1.75f, 1.30f, 2.55f};
        c.target = {0.0f, -0.08f, 0.05f};
    }
    return c;
}

} // namespace

int main(int argc, char** argv) {
    std::string screenshot, view = "hero", mode = "heyball", quality = "high";
    int width = 1280, height = 760;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--screenshot") screenshot = next();
        else if (a == "--view") view = next();
        else if (a == "--mode") mode = next();
        else if (a == "--quality") quality = next();
        else if (a == "--width") width = std::stoi(next());
        else if (a == "--height") height = std::stoi(next());
    }
    app::GraphicsQuality q = app::GraphicsQuality::High;
    if (quality == "low") q = app::GraphicsQuality::Low;
    else if (quality == "medium") q = app::GraphicsQuality::Medium;
    else if (quality == "ultra") q = app::GraphicsQuality::Ultra;

    unsigned flags = FLAG_WINDOW_RESIZABLE;
    if (app::presetFor(q).msaa) flags |= FLAG_MSAA_4X_HINT;
    if (screenshot.empty()) flags |= FLAG_VSYNC_HINT;
    SetConfigFlags(flags);
    InitWindow(width, height, "3D Pool - JOY Q8");
    SetExitKey(KEY_NULL);

    MatchConfig cfg{};
    cfg.ruleset = mode == "snooker" ? GameRulesetType::Snooker
                  : (mode == "9ball" || mode == "nineball") ? GameRulesetType::NineBall
                                                             : GameRulesetType::Heyball;
    cfg.playMode = PlayMode::Local2Player;
    MatchController mc;
    mc.startMatch(cfg);
    const auto p = mc.phase();
    mc.placeCueBall(mc.geometry().findValidCueBallSpot(p == TurnPhase::BallInHandBehindHeadString,
                                                       p == TurnPhase::PlaceCueInD, mc.table()));

    renderer::SceneRenderer scene;
    if (!scene.init(mc.geometry(), cfg.ruleset, q, GetRenderWidth(), GetRenderHeight())) {
        CloseWindow();
        return 2;
    }

    int frames = 0;
    while (!WindowShouldClose()) {
        if (IsWindowResized()) scene.resize(GetRenderWidth(), GetRenderHeight());
        renderer::SceneFrame f{};
        f.camera = viewPreset(view, mc);
        f.table = &mc.renderTable();
        f.hideCanopy = (view == "overhead" || view == "2");
        f.showCue = (view != "overhead" && view != "legs");
        const auto& cue = mc.table().cueBall().pos;
        Vec2 target{0.0, mc.geometry().spec().footSpotZ};
        f.cue.aimYaw = std::atan2(target.x - cue.x, -(target.z - cue.z));
        f.cue.elevationDeg = 4.0;
        f.cue.pullBack = 0.06;
        f.showAim = f.showCue;
        f.preview = mc.physics().computeAimPreview(mc.table(), f.cue.aimYaw);
        BeginDrawing();
        scene.render(f);
        EndDrawing();
        if (!screenshot.empty() && ++frames >= 4) {
            TakeScreenshot(screenshot.c_str());
            break;
        }
    }
    scene.shutdown();
    CloseWindow();
    return 0;
}
