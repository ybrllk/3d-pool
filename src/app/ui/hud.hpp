#pragma once

#include "app/app_settings.hpp"
#include "app/input/camera_rig.hpp"
#include "core/match_controller.hpp"

namespace snooker::ui {

struct HudActions {
    bool openPauseMenu = false;
    bool openSettings = false;
    bool togglePracticeBallDrag = false;
    bool requestUndo = false;
    bool requestRetry = false;
    bool requestRerack = false;
    bool switchDrill = false;
    PracticeDrill selectedDrill = PracticeDrill::Standard15Red;
    bool switchCamera = false;
    input::CameraView selectedCamera = input::CameraView::CueAimPOV;
    bool nominateColor = false;
    BallColor nominatedColor = BallColor::Black;
};

// Classic Snooker Club broadcast/clubhouse scoreboard HUD, color nomination pills, and Practice bar
class Hud {
public:
    HudActions draw(const MatchController& match, input::CameraView activeView,
                    const app::AppSettings& settings, bool practiceBallDragMode,
                    int fps);
};

} // namespace snooker::ui
