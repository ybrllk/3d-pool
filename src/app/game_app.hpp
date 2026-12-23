#pragma once

#include "app/app_settings.hpp"
#include "app/audio/audio_engine.hpp"
#include "app/launch_options.hpp"
#include "app/input/aim_helper.hpp"
#include "app/input/camera_rig.hpp"
#include "app/input/cursor_policy.hpp"
#include "app/input/esc_router.hpp"
#include "app/input/gamepad.hpp"
#include "app/input/placement_drag.hpp"
#include "app/input/stroke_controller.hpp"
#include "app/ball_trails.hpp"
#include "app/perf_stats.hpp"
#include "app/renderer/gpu_timer.hpp"
#include "app/renderer/scene_renderer.hpp"
#include "app/text/language.hpp"
#include "app/ui/hud.hpp"
#include "app/ui/hud_layout.hpp"
#include "app/ui/imgui_raylib.hpp"
#include "app/ui/menus.hpp"
#include "app/career/progress.hpp"
#include "app/training/flow.hpp"
#include "app/training/progress.hpp"
#include "app/ui/career_model.hpp"
#include "app/ui/training_model.hpp"
#include "app/ui/toast_queue.hpp"
#include "app/window_manager.hpp"
#include "core/match_controller.hpp"

#include <functional>
#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace snooker::app {

class GameApp {
public:
    explicit GameApp(LaunchOptions opts);
    ~GameApp();
    GameApp(const GameApp&) = delete;
    GameApp& operator=(const GameApp&) = delete;

    int run();

private:
    friend class E2ESuite;

    enum class Screen { Start, Career, Training, Playing };

    // ---- lifecycle ----
    bool initWindowAndRenderer();
    void shutdown();
    void startMatch(const ui::StartChoice& c);
    void startCareerMatch(int rival);
    void beginMatch(const MatchConfig& cfg);
    uint64_t matchSeed() const;
    std::array<std::string, 2> playerNames() const;
    void applyLanguage(); // A change waits for the next frame, so none is half and half
    void enterTable();   // From a menu to the match
    void openCareer();
    void openTraining();
    void startExercise(int id);
    void setUpTry(); // The balls of the present try
    void trackTraining(double dt);
    void skipLesson();
    bool inLesson() const { return exercise_ && training::isLesson(exercise_->session().id()); }
    void trackCareer();  // Stars and figures, shot by shot; books the match when it ends
    void rebuildScene();
    void applyQuality();
    void applyLooks();
    void saveSettingsIfDirty();

    // ---- per frame ----
    void frame(double dt, bool deterministic);
    void handleGlobalKeys();
    void routeEscapeKey();
    void handleGameplayInput(double dt);
    void readPad(double dt, bool deterministic); // Which controller, and whether it or the mouse is in use
    void handlePadButtons();
    bool canCallPocket() const;
    void cyclePocket(int dir);
    void cycleCamera();
    void toggleReplay();
    void undoShot();
    void retryShot();
    void callPushOut();
    void updatePocketCall();
    void updateCamera(double dt);
    void processAudio();
    void postShotFeedback();
    ui::HudModel buildHud() const;
    void drawUi();
    void renderScene();
    void syncViewport();
    void paceFrames(double dt); // Fewer frames while nobody is playing
    bool overlayOpen() const;
    bool menusOpen() const; // A screen or panel has the keys
    void updateCursorLock(bool deterministic);

    // ---- helpers ----
    Camera3D raylibCamera() const;
    std::optional<Vec2> mouseOnSlate() const;
    input::CameraContext cameraContext() const;
    std::optional<ShotInput> opponentShot() const; // The one the computer is lining up or has just hit
    double drawnCueElevation() const;
    const TableState& displayTable() const;
    bool humanCanShoot() const;
    bool humanPlacing() const;
    void autoPlaceCueBall();
    // For pictures and checks: plays on, with a second computer player on the player's side, until
    // the opponent's turn is as asked. False if it never was.
    bool playUntil(const std::function<bool(const AITurn&)>& wanted, int maxSteps);
    const AimPreview& aimPreview(); // Shot-aware preview for the current aim and spin, cached
    void aimAtRack();
    double panFor(const Vec3& p) const;
    void toast(const std::string& t, ui::ToastKind k = ui::ToastKind::Info, double life = 3.0) { toasts_.push(t, k, life); }
    std::optional<Camera3D> showcaseCamera() const;

    LaunchOptions opts_;
    std::filesystem::path settingsPath_;
    AppSettings settings_{};
    bool settingsDirty_ = false;
    std::optional<text::Language> newLanguage_;

    MatchController mc_;
    ui::StartChoice choice_{};

    career::Progress progress_{};
    std::filesystem::path careerPath_; // Empty: nothing is kept
    int careerChoice_ = 0;             // Rival shown on the career screen
    int careerRival_ = -1;             // Rival being played, -1 in any other match
    career::MatchTracker careerMatch_;
    std::optional<ui::CareerResult> careerResult_;

    training::Progress trained_{};
    std::filesystem::path trainingPath_; // Empty: nothing is kept
    int trainingChoice_ = 0;             // Marked on the Training screen
    std::optional<training::Flow> exercise_; // The one being played
    bool trainingNews_ = false;          // The exercise just finished set a new best
    std::optional<ui::TrainingResult> trainingResult_;
    renderer::SceneRenderer scene_;
    input::CameraRig cam_;
    input::StrokeController stroke_;
    audio::AudioEngine audio_;
    WindowManager window_;
    ui::ImGuiRaylibBackend gui_;
    ui::Hud hud_;
    ui::HintFader hint_;     // Bottom-left control hint: first few shots only
    ui::MiscueNote miscueNote_;
    ui::BannerFader banner_; // Rule banners show for a few seconds, then fade
    int humanShots_ = 0;
    // The aim line simulates the stroke up to first contact; redo it only when its inputs change.
    struct AimCache {
        bool valid = false;
        ShotInput shot{};
        std::array<Vec3, kMaxBalls> ballPos{};
        double simTime = 0.0;
        AimPreview preview{};
    } aimCache_;
    input::PocketCaller caller_; // Heyball 8-ball called pocket (human turns)
    ui::Menus menus_;
    ui::ToastQueue toasts_;

    Screen screen_ = Screen::Playing;
    bool paused_ = false;
    bool showControls_ = false;
    bool quit_ = false;
    bool sceneReady_ = false;
    std::string showcase_;           // Fixed presentation view until the user takes the camera
    int lastViewportW_ = 0, lastViewportH_ = 0;
    bool suppressMouse_ = false;
    bool rmbCameraDrag_ = false;
    int dragBall_ = -1;
    bool placeValid_ = true;
    input::PlacementDrag placeDrag_;
    bool wasPlacing_ = false;
    bool hudFullscreenRequest_ = false;
    TurnPhase prevPhase_ = TurnPhase::Aiming;
    std::size_t eventsSeen_ = 0;
    double soundTime_ = 0.0;     // Shot time up to which the hits have been heard
    bool wasSimulating_ = false; // ... at the last look
    std::size_t replayEventIdx_ = 0;
    double prevClock_ = 1e9;
    double startOrbitYaw_ = 0.0;
    double fpsTimer_ = 0.0;
    int fpsFrames_ = 0, fps_ = 0;
    std::vector<double> frameMs_;
    renderer::GpuTimer gpuTimer_;
    PerfStats perf_;
    BallTrails trails_;
    FrameSample sample_{};
    double prevFrameStart_ = -1.0;
    input::EscAction escAction_ = input::EscAction::None; // This frame's Esc owner
    bool perfOverlay_ = false;       // F3 readout: GPU name, frame-time breakdown, bottleneck
    input::CameraInput camInput_{};
    bool pendingCancel_ = false;
    bool scriptedInput_ = false;     // E2E drives the stroke controller directly
    std::string captureNow_;         // Screenshot path to grab before the buffer swap
    bool prevTableOpen_ = true;
    double idleSeconds_ = 0.0; // Since the last mouse input
    int framesRun_ = 0;
    input::CursorPolicy cursor_;
    input::GamepadInput pad_;
    input::DeviceTracker device_;
    input::PadMenuGate padMenu_;
    std::optional<input::PadRaws> scriptedPad_; // E2E: stands in for the hardware
    bool pointerHidden_ = false;
    bool padEditing_ = false;    // A slider is being moved with the controller
    bool padHinted_ = false;     // The controller's own hint has had its turn
    bool padUnknownTold_ = false;
    int hintFrom_ = 0;           // Shots taken when the present hint appeared
    Vector2 cursorRestore_{0.0f, 0.0f};
};

int runApp(int argc, char** argv);

} // namespace snooker::app
