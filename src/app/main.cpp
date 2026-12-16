#include "app/app_settings.hpp"
#include "app/input/camera_rig.hpp"
#include "app/input/stroke_controller.hpp"
#include "app/renderer/ball_renderer.hpp"
#include "app/renderer/club_scene.hpp"
#include "app/renderer/club_shader.hpp"
#include "app/renderer/cue_renderer.hpp"
#include "app/renderer/table_mesh.hpp"
#include "app/ui/hud.hpp"
#include "app/ui/imgui_raylib.hpp"
#include "app/ui/menus.hpp"
#include "app/ui/spin_widget.hpp"
#include "core/match_controller.hpp"

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

using namespace snooker;

namespace {

void applyFpsSettings(const app::AppSettings& settings) {
    switch (settings.fpsCap) {
        case app::FpsCapMode::VSync:
            SetWindowState(FLAG_VSYNC_HINT);
            SetTargetFPS(0);
            break;
        case app::FpsCapMode::Cap60:
            ClearWindowState(FLAG_VSYNC_HINT);
            SetTargetFPS(60);
            break;
        case app::FpsCapMode::Cap120:
            ClearWindowState(FLAG_VSYNC_HINT);
            SetTargetFPS(120);
            break;
        case app::FpsCapMode::Cap144:
            ClearWindowState(FLAG_VSYNC_HINT);
            SetTargetFPS(144);
            break;
        case app::FpsCapMode::Uncapped:
            ClearWindowState(FLAG_VSYNC_HINT);
            SetTargetFPS(0);
            break;
    }
}

// Finds nearest active ball within pickRadius of an XZ point on the slate
int pickBallNearXZ(const TableState& table, const Vec2& xz, double pickRadius = 0.055) {
    int bestId = -1;
    double bestD2 = pickRadius * pickRadius;
    for (const auto& b : table.balls) {
        if (!b.inTable || b.pocketed) continue;
        double dx = b.pos.x - xz.x;
        double dz = b.pos.z - xz.z;
        double d2 = dx * dx + dz * dz;
        if (d2 < bestD2) {
            bestD2 = d2;
            bestId = b.id;
        }
    }
    return bestId;
}

// Computes an intuitive default aim yaw pointing from the cue ball toward the nearest legal ball "on"
double computeHelpfulAimYaw(const MatchController& match) {
    const auto& cue = match.table().cueBall();
    if (!cue.inTable || cue.pocketed) return 0.0;

    double bestD2 = std::numeric_limits<double>::max();
    Vec2 bestDir{0.0, -1.0};
    for (const auto& b : match.table().balls) {
        if (!match.rules().isBallOn(match.frame(), b)) continue;
        double dx = b.pos.x - cue.pos.x;
        double dz = b.pos.z - cue.pos.z;
        double d2 = dx * dx + dz * dz;
        if (d2 > 1e-6 && d2 < bestD2) {
            bestD2 = d2;
            bestDir = {dx, dz};
        }
    }
    return std::atan2(bestDir.x, -bestDir.z);
}

} // namespace

int main(int argc, char** argv) {
    std::string screenshotPath;
    std::string captureScenario;
    bool hideMenuForCapture = false;
    int captureView = 0;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--screenshot" && i + 1 < argc) {
            screenshotPath = argv[++i];
        } else if (arg == "--nomenu") {
            hideMenuForCapture = true;
        } else if (arg == "--view" && i + 1 < argc) {
            captureView = std::stoi(argv[++i]);
        } else if (arg == "--scenario" && i + 1 < argc) {
            captureScenario = argv[++i];
        }
    }

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(1280, 760, "Classic Snooker Club 3D - WPBSA Competition Edition");
    SetExitKey(KEY_NULL);

    app::AppSettings settings{};
    applyFpsSettings(settings);

    MatchController match;
    renderer::ClubLitShader litShader;
    renderer::ClubScene clubScene;
    renderer::TableMesh tableMesh;
    renderer::BallRenderer ballRenderer;
    renderer::CueRenderer cueRenderer;
    input::CameraRig cameraRig;
    input::StrokeController strokeCtrl;
    ui::ImGuiRaylibBackend imgui;
    ui::SpinWidget spinWidget;
    ui::Hud hud;
    ui::Menus menus;

    litShader.init();
    clubScene.init(match.geometry(), litShader);
    tableMesh.init(match.geometry(), litShader);
    ballRenderer.init(match.geometry().spec().ballRadius);
    cueRenderer.init(litShader);
    imgui.init();

    if (hideMenuForCapture) {
        menus.setMainMenuOpen(false);
        match.confirmCueBallPlacement();
        strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
    }
    if (captureScenario == "side_elevated") {
        // Test case reported by user: cue ball tight against right side cushion aiming toward top-left pocket with high elevation!
        double R = match.geometry().spec().ballRadius;
        double hw = match.geometry().spec().halfWidth();
        match.tableMutable().cueBall().pos = {hw - R - 0.008, R, -0.45};
        // Place a red lined up for a cut into the Top-Left corner pocket
        match.tableMutable().balls[kFirstRedId].pos = {-0.46, R, -1.36};
        Vec2 cueXZ{match.table().cueBall().pos.x, match.table().cueBall().pos.z};
        Vec2 redXZ{-0.46, -1.36};
        Vec2 toRed = (redXZ - cueXZ).normalized();
        strokeCtrl.resetForNewTurn(match.table(), std::atan2(toRed.x, -toRed.z));
        // Also simulate steep 28 deg elevation
        strokeCtrl.setTipOffset(0.35, -0.45);
    } else if (captureScenario == "pot_shot") {
        // Classic crisp blue-to-middle or red-to-corner pot shot showing pockets clearly
        double R = match.geometry().spec().ballRadius;
        match.tableMutable().cueBall().pos = {0.22, R, -0.58};
        match.tableMutable().balls[kFirstRedId].pos = {0.56, R, -1.38};
        Vec2 toRed = (Vec2{0.56, -1.38} - Vec2{0.22, -0.58}).normalized();
        strokeCtrl.resetForNewTurn(match.table(), std::atan2(toRed.x, -toRed.z));
    }
    if (captureView == 1) cameraRig.setView(input::CameraView::FreeOrbit);
    else if (captureView == 2) cameraRig.setView(input::CameraView::Overhead);

    bool practiceBallDragMode = false;
    int draggedBallId = -1;
    bool shouldQuit = false;
    int renderedFrames = 0;
    TurnPhase prevPhase = match.frame().phase;

    while (!WindowShouldClose() && !shouldQuit) {
        const float dt = std::min(GetFrameTime(), 0.05f);
        const bool modalOpen = menus.isAnyModalOpen(match);
        const bool uiMouse = imgui.wantsMouse();
        const bool uiKeys = imgui.wantsKeyboard();

        // Toggle Pause / Main Menu with Esc (only if no active stroke is being cancelled)
        if (!uiKeys && IsKeyPressed(KEY_ESCAPE) && !strokeCtrl.isStrokeActive()) {
            if (menus.isSettingsOpen()) {
                menus.setSettingsOpen(false);
            } else {
                menus.setMainMenuOpen(!menus.isMainMenuOpen());
            }
        }

        // Camera View hotkeys: [1] Cue POV, [2] Free Orbit, [3] Overhead
        if (!modalOpen && !uiKeys) {
            if (IsKeyPressed(KEY_ONE))   cameraRig.setView(input::CameraView::CueAimPOV);
            if (IsKeyPressed(KEY_TWO) && match.frame().ballOn != BallOnType::AnyColor) {
                cameraRig.setView(input::CameraView::FreeOrbit);
            }
            if (IsKeyPressed(KEY_THREE) && match.frame().ballOn != BallOnType::AnyColor) {
                cameraRig.setView(input::CameraView::Overhead);
            }
            // Dedicated camera hotkeys F1/F2/F3 always work even when 2-7 are color nominations
            if (IsKeyPressed(KEY_F1)) cameraRig.setView(input::CameraView::CueAimPOV);
            if (IsKeyPressed(KEY_F2)) cameraRig.setView(input::CameraView::FreeOrbit);
            if (IsKeyPressed(KEY_F3)) cameraRig.setView(input::CameraView::Overhead);

            // Color Nomination Override hotkeys [2..7] when on AnyColor
            if (match.frame().phase == TurnPhase::Aiming &&
                match.frame().ballOn == BallOnType::AnyColor) {
                if (IsKeyPressed(KEY_TWO))   match.rules().nominateColor(match.frameMutable(), BallColor::Yellow);
                if (IsKeyPressed(KEY_THREE)) match.rules().nominateColor(match.frameMutable(), BallColor::Green);
                if (IsKeyPressed(KEY_FOUR))  match.rules().nominateColor(match.frameMutable(), BallColor::Brown);
                if (IsKeyPressed(KEY_FIVE))  match.rules().nominateColor(match.frameMutable(), BallColor::Blue);
                if (IsKeyPressed(KEY_SIX))   match.rules().nominateColor(match.frameMutable(), BallColor::Pink);
                if (IsKeyPressed(KEY_SEVEN)) match.rules().nominateColor(match.frameMutable(), BallColor::Black);
            }

            // Solo Practice quick hotkeys: [Z] Undo, [R] Retry, [M] Move Any Ball
            if (match.config().mode == GameMode::SoloPractice &&
                match.frame().phase != TurnPhase::Simulating) {
                if (IsKeyPressed(KEY_Z)) {
                    match.undoLastShot();
                    strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
                }
                if (IsKeyPressed(KEY_R)) {
                    match.retryLastShot();
                    strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
                }
                if (IsKeyPressed(KEY_M)) {
                    practiceBallDragMode = !practiceBallDragMode;
                    draggedBallId = -1;
                    strokeCtrl.cancelStroke();
                }
            }
        }

        // Handle Phase Transitions (auto-point cue gently toward legal ball on when a turn starts)
        if (match.frame().phase != prevPhase) {
            if (match.frame().phase == TurnPhase::Aiming && prevPhase == TurnPhase::Simulating) {
                strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
            }
            if (match.frame().phase == TurnPhase::PlaceCueInD) {
                strokeCtrl.cancelStroke();
            }
            prevPhase = match.frame().phase;
        }

        // -------------------------------------------------------------------
        // PHASE-SPECIFIC INTERACTION
        // -------------------------------------------------------------------
        int highlightBallId = -1;

        if (!modalOpen) {
            if (match.frame().phase == TurnPhase::Simulating) {
                match.stepSimulation(static_cast<double>(dt));
            } else if (match.frame().phase == TurnPhase::PlaceCueInD) {
                // Place Cue Ball inside the D via cursor glide or arrow keys + Click/Enter
                if (!uiMouse) {
                    if (auto hit = cameraRig.screenToSlateXZ(GetMousePosition())) {
                        match.setCueBallPositionInD(*hit);
                    }
                    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                        if (match.confirmCueBallPlacement()) {
                            strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
                        }
                    }
                }
                if (!uiKeys) {
                    Vec2 cur{match.table().cueBall().pos.x, match.table().cueBall().pos.z};
                    double nudge = 0.25 * dt;
                    if (IsKeyDown(KEY_LEFT))  cur.x -= nudge;
                    if (IsKeyDown(KEY_RIGHT)) cur.x += nudge;
                    if (IsKeyDown(KEY_UP))    cur.z -= nudge;
                    if (IsKeyDown(KEY_DOWN))  cur.z += nudge;
                    match.setCueBallPositionInD(cur);

                    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) {
                        if (match.confirmCueBallPlacement()) {
                            strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
                        }
                    }
                }
            } else if (practiceBallDragMode && match.config().mode == GameMode::SoloPractice) {
                // Solo Practice Free Ball Placement (click-drag any ball on the table)
                if (!uiMouse) {
                    auto hit = cameraRig.screenToSlateXZ(GetMousePosition());
                    if (hit) {
                        if (draggedBallId == -1) {
                            highlightBallId = pickBallNearXZ(match.table(), *hit);
                            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && highlightBallId != -1) {
                                draggedBallId = highlightBallId;
                            }
                        } else {
                            highlightBallId = draggedBallId;
                            match.moveBallInPractice(draggedBallId, *hit);
                            if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                                draggedBallId = -1;
                            }
                        }
                    }
                }
            } else if (match.frame().phase == TurnPhase::Aiming) {
                // Free Ball nomination by clicking a ball on the table (when Free Ball active & not yet picked)
                if (match.frame().freeBallActive && !uiMouse && !strokeCtrl.isStrokeActive()) {
                    if (auto hit = cameraRig.screenToSlateXZ(GetMousePosition())) {
                        int picked = pickBallNearXZ(match.table(), *hit);
                        if (picked > kCueBallId) {
                            highlightBallId = picked;
                            if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                                match.rules().nominateFreeBall(match.frameMutable(), match.table(), picked);
                            }
                        }
                    }
                }

                // Auto-nominate color closest to aim line when on AnyColor
                match.rules().updateAutoNomination(match.frameMutable(), match.table(), strokeCtrl.aimYaw());

                // Update StrokeController (Pull-back & Push-forward + live micro-aim)
                auto firedShot = strokeCtrl.update(
                    match.table(), match.geometry(), cameraRig.view(), settings,
                    true, uiMouse, uiKeys, dt
                );
                if (firedShot.has_value()) {
                    match.executeShot(*firedShot);
                }
            }
        }

        // Update Camera Rig
        double camElev = (captureScenario == "side_elevated")
                             ? std::max(28.0, strokeCtrl.effectiveElevationDeg())
                             : strokeCtrl.effectiveElevationDeg();
        cameraRig.update(
            match.table(), strokeCtrl.aimYaw(), camElev,
            match.frame().phase == TurnPhase::Simulating,
            strokeCtrl.isStrokeActive(), uiMouse || modalOpen, dt
        );

        // Compute Ghost-Ball Aim Preview when aiming
        AimPreview preview{};
        const bool showAimingOverlays =
            (match.frame().phase == TurnPhase::Aiming) && !practiceBallDragMode;
        if (showAimingOverlays) {
            preview = match.physics().computeAimPreview(match.table(), strokeCtrl.aimYaw());
        }

        // -------------------------------------------------------------------
        // RENDER 3D SCENE (CLASSIC SNOOKER CLUB)
        // -------------------------------------------------------------------
        BeginDrawing();
        ClearBackground(Color{18, 12, 9, 255});

        BeginMode3D(cameraRig.camera());
        litShader.beginFrame(cameraRig.camera());
        clubScene.draw(litShader, settings, cameraRig.view() == input::CameraView::Overhead);
        tableMesh.draw(match.geometry(), litShader, match.frame().phase == TurnPhase::PlaceCueInD, settings);
        ballRenderer.draw(match.table(), cameraRig.camera(), highlightBallId, settings);

        if (showAimingOverlays) {
            cueRenderer.drawAimAssist(
                match.table(), preview, strokeCtrl.aimYaw(),
                settings.aimAssist, match.geometry().spec().ballRadius
            );
            double drawElev = (captureScenario == "side_elevated")
                                  ? std::max(28.0, strokeCtrl.effectiveElevationDeg())
                                  : strokeCtrl.effectiveElevationDeg();
            cueRenderer.drawCue(
                match.table(), litShader, strokeCtrl.aimYaw(), drawElev,
                strokeCtrl.tipOffsetX(), strokeCtrl.tipOffsetY(),
                strokeCtrl.pullBackMeters(), true
            );
        }
        EndMode3D();

        // -------------------------------------------------------------------
        // RENDER IMGUI HUD & MODALS
        // -------------------------------------------------------------------
        imgui.beginFrame();

        auto hudActs = hud.draw(match, cameraRig.view(), settings, practiceBallDragMode, GetFPS());
        if (hudActs.openPauseMenu) menus.setMainMenuOpen(true);
        if (hudActs.openSettings) menus.setSettingsOpen(true);
        if (hudActs.togglePracticeBallDrag) {
            practiceBallDragMode = !practiceBallDragMode;
            draggedBallId = -1;
            strokeCtrl.cancelStroke();
        }
        if (hudActs.requestUndo) {
            match.undoLastShot();
            strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
        }
        if (hudActs.requestRetry) {
            match.retryLastShot();
            strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
        }
        if (hudActs.requestRerack) {
            match.restartCurrentFrame();
            strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
        }
        if (hudActs.switchDrill) {
            MatchConfig cfg = match.config();
            cfg.mode = GameMode::SoloPractice;
            cfg.practiceDrill = hudActs.selectedDrill;
            match.startMatch(cfg);
            practiceBallDragMode = false;
            strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
        }
        if (hudActs.switchCamera) {
            cameraRig.setView(hudActs.selectedCamera);
        }
        if (hudActs.nominateColor) {
            match.rules().nominateColor(match.frameMutable(), hudActs.nominatedColor);
        }

        if (!menus.isMainMenuOpen()) {
            spinWidget.draw(strokeCtrl, match.frame().phase == TurnPhase::Aiming && !modalOpen);
        }

        auto menuActs = menus.draw(match, settings);
        if (menuActs.startMatch) {
            match.startMatch(menuActs.newMatchConfig);
            practiceBallDragMode = false;
            draggedBallId = -1;
            cameraRig.setView(input::CameraView::CueAimPOV);
            strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
        }
        if (menuActs.concedeFrame) match.concedeFrame();
        if (menuActs.nextFrame) {
            match.startNextFrame();
            strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
        }
        if (menuActs.restartFrame) {
            match.restartCurrentFrame();
            strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
        }
        if (menuActs.resolveFoul) {
            match.resolveFoulChoice(menuActs.foulChoice);
            strokeCtrl.resetForNewTurn(match.table(), computeHelpfulAimYaw(match));
        }
        if (menuActs.applyDisplaySettings) {
            applyFpsSettings(settings);
        }
        if (menuActs.quitApp) {
            shouldQuit = true;
        }

        imgui.endFrame();
        EndDrawing();

        ++renderedFrames;
        if (!screenshotPath.empty() && renderedFrames >= 3) {
            TakeScreenshot(screenshotPath.c_str());
            shouldQuit = true;
        }
    }

    imgui.shutdown();
    cueRenderer.shutdown();
    ballRenderer.shutdown();
    tableMesh.shutdown();
    clubScene.shutdown();
    litShader.shutdown();
    CloseWindow();
    return 0;
}
