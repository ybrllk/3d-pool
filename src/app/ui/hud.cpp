#include "app/ui/hud.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace snooker::ui {

namespace {
ImVec4 imguiColorForBall(BallColor c) {
    switch (c) {
        case BallColor::Red:    return ImVec4(0.82f, 0.14f, 0.16f, 1.0f);
        case BallColor::Yellow: return ImVec4(0.92f, 0.78f, 0.12f, 1.0f);
        case BallColor::Green:  return ImVec4(0.14f, 0.62f, 0.28f, 1.0f);
        case BallColor::Brown:  return ImVec4(0.58f, 0.34f, 0.16f, 1.0f);
        case BallColor::Blue:   return ImVec4(0.16f, 0.42f, 0.86f, 1.0f);
        case BallColor::Pink:   return ImVec4(0.94f, 0.52f, 0.64f, 1.0f);
        case BallColor::Black:  return ImVec4(0.16f, 0.16f, 0.18f, 1.0f);
        case BallColor::Cue:    return ImVec4(0.94f, 0.92f, 0.86f, 1.0f);
    }
    return ImVec4(1, 1, 1, 1);
}
} // namespace

HudActions Hud::draw(const MatchController& match, input::CameraView activeView,
                     const app::AppSettings& settings, bool practiceBallDragMode,
                     int fps) {
    HudActions actions{};
    ImGuiIO& io = ImGui::GetIO();
    const FrameState& frame = match.frame();
    const MatchConfig& cfg = match.config();
    const int ptsRem = match.rules().pointsRemainingOnTable(frame, match.table());
    const int scoreDiff = std::abs(frame.scores[0] - frame.scores[1]);

    ImGuiWindowFlags fixedFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                  ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar;

    // -----------------------------------------------------------------------
    // 1. TOP-CENTER CLASSIC SNOOKER CLUB SCOREBOARD
    // -----------------------------------------------------------------------
    const float sbW = 620.0f;
    const float sbH = 92.0f;
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - sbW) * 0.5f, 12.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(sbW, sbH), ImGuiCond_Always);

    if (ImGui::Begin("##Scoreboard", nullptr, fixedFlags)) {
        if (cfg.mode == GameMode::Local2Player) {
            ImGui::Columns(3, nullptr, false);
            ImGui::SetColumnWidth(0, 220.0f);
            ImGui::SetColumnWidth(1, 180.0f);
            ImGui::SetColumnWidth(2, 220.0f);

            // Player 1
            bool p1Active = (frame.activePlayer == 0);
            ImGui::TextColored(p1Active ? ImVec4(0.96f, 0.82f, 0.36f, 1.0f) : ImVec4(0.75f, 0.72f, 0.65f, 1.0f),
                               "%s%s", p1Active ? "> " : "  ", cfg.playerNames[0].c_str());
            ImGui::Text("Score: %d  (Hi: %d)", frame.scores[0], frame.highestBreak[0]);

            ImGui::NextColumn();
            // Center Frame Counter & Remaining Points
            ImGui::TextColored(ImVec4(0.88f, 0.74f, 0.38f, 1.0f),
                               "Frame %d  (%d - %d)  Bo%d",
                               match.currentFrameNumber(), match.framesWon()[0],
                               match.framesWon()[1], cfg.bestOfFrames);
            ImGui::Text("Break: %d  |  Rem: %d", frame.currentBreak, ptsRem);
            ImGui::TextDisabled("Diff: %d%s", scoreDiff,
                                (scoreDiff > ptsRem) ? " (Snookers req.)" : "");

            ImGui::NextColumn();
            // Player 2
            bool p2Active = (frame.activePlayer == 1);
            ImGui::TextColored(p2Active ? ImVec4(0.96f, 0.82f, 0.36f, 1.0f) : ImVec4(0.75f, 0.72f, 0.65f, 1.0f),
                               "%s%s", p2Active ? "> " : "  ", cfg.playerNames[1].c_str());
            ImGui::Text("Score: %d  (Hi: %d)", frame.scores[1], frame.highestBreak[1]);
            ImGui::Columns(1);
        } else {
            // Solo Practice Scoreboard
            const char* drillName = (cfg.practiceDrill == PracticeDrill::LineUpDrill)
                                        ? "Line-Up Drill"
                                        : (cfg.practiceDrill == PracticeDrill::ColorsClearance
                                               ? "Colors Clearance"
                                               : "Standard 15-Red");
            ImGui::TextColored(ImVec4(0.92f, 0.78f, 0.38f, 1.0f), "SOLO PRACTICE - %s", drillName);
            ImGui::SameLine(340.0f);
            ImGui::Text("Break: %d   |   High: %d   |   Rem: %d",
                        frame.currentBreak, frame.highestBreak[0], ptsRem);
        }

        // Status / Ball-On Banner line
        ImGui::Separator();
        BallColor onBadgeColor = BallColor::Red;
        const char* onLabel = "RED";
        if (frame.freeBallActive) {
            onBadgeColor = BallColor::Cue;
            onLabel = "FREE BALL";
        } else if (frame.ballOn == BallOnType::AnyColor) {
            onBadgeColor = frame.nominatedColor;
            onLabel = ballColorName(frame.nominatedColor);
        } else if (frame.ballOn == BallOnType::SpecificColor) {
            onBadgeColor = frame.specificColorOn;
            onLabel = ballColorName(frame.specificColorOn);
        }

        ImGui::TextColored(imguiColorForBall(onBadgeColor), "[ON: %s]", onLabel);
        if (frame.touching.isTouching) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.68f, 0.18f, 1.0f), "[TOUCHING %s]",
                               ballColorName(frame.touching.color));
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(frame.statusBanner.c_str());
    }
    ImGui::End();

    // -----------------------------------------------------------------------
    // 2. COLOR NOMINATION OVERRIDE BAR (when on AnyColor)
    // -----------------------------------------------------------------------
    if (frame.phase == TurnPhase::Aiming && frame.ballOn == BallOnType::AnyColor) {
        const float nomW = 430.0f;
        ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - nomW) * 0.5f, 110.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(nomW, 44.0f), ImGuiCond_Always);
        if (ImGui::Begin("##ColorNomination", nullptr, fixedFlags)) {
            ImGui::TextDisabled("Nominate:");
            constexpr std::pair<BallColor, const char*> kCols[] = {
                {BallColor::Yellow, "2:Yel"}, {BallColor::Green, "3:Grn"},
                {BallColor::Brown,  "4:Brn"}, {BallColor::Blue,  "5:Blu"},
                {BallColor::Pink,   "6:Pnk"}, {BallColor::Black, "7:Blk"}
            };
            for (const auto& [col, lbl] : kCols) {
                ImGui::SameLine();
                bool selected = (frame.nominatedColor == col);
                if (selected) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.58f, 0.22f, 1.0f));
                }
                if (ImGui::SmallButton(lbl)) {
                    actions.nominateColor = true;
                    actions.nominatedColor = col;
                }
                if (selected) ImGui::PopStyleColor();
            }
        }
        ImGui::End();
    }

    // -----------------------------------------------------------------------
    // 3. TOP-LEFT SOLO PRACTICE TOOLBAR (or Top-Left Menu shortcut in 2P)
    // -----------------------------------------------------------------------
    ImGui::SetNextWindowPos(ImVec2(14.0f, 12.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(cfg.mode == GameMode::SoloPractice ? 268.0f : 185.0f, 0.0f),
                             ImGuiCond_Always);
    if (ImGui::Begin("##TopLeftTools", nullptr, fixedFlags | ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ImGui::SmallButton("Menu [Esc]")) actions.openPauseMenu = true;
        ImGui::SameLine();
        if (ImGui::SmallButton("Settings")) actions.openSettings = true;

        if (cfg.mode == GameMode::SoloPractice) {
            ImGui::Separator();
            if (ImGui::SmallButton("Undo [Z]")) actions.requestUndo = true;
            ImGui::SameLine();
            if (ImGui::SmallButton("Retry [R]")) actions.requestRetry = true;
            ImGui::SameLine();
            if (ImGui::SmallButton("Re-rack")) actions.requestRerack = true;

            if (practiceBallDragMode) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.76f, 0.54f, 0.16f, 1.0f));
            }
            if (ImGui::Button(practiceBallDragMode ? "Moving Balls: ON [M]" : "Move Any Ball [M]",
                              ImVec2(-1.0f, 0.0f))) {
                actions.togglePracticeBallDrag = true;
            }
            if (practiceBallDragMode) ImGui::PopStyleColor();

            ImGui::TextDisabled("Drills:");
            if (ImGui::SmallButton("15-Red")) {
                actions.switchDrill = true;
                actions.selectedDrill = PracticeDrill::Standard15Red;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Line-Up")) {
                actions.switchDrill = true;
                actions.selectedDrill = PracticeDrill::LineUpDrill;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Colors")) {
                actions.switchDrill = true;
                actions.selectedDrill = PracticeDrill::ColorsClearance;
            }
        }
    }
    ImGui::End();

    // -----------------------------------------------------------------------
    // 4. TOP-RIGHT FPS & AIM ASSIST STATUS
    // -----------------------------------------------------------------------
    if (settings.showFpsCounter) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 210.0f, 12.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(196.0f, 0.0f), ImGuiCond_Always);
        if (ImGui::Begin("##FpsBadge", nullptr, fixedFlags | ImGuiWindowFlags_AlwaysAutoResize)) {
            const char* assistStr = (settings.aimAssist == app::AimAssistMode::FullAssist)
                                        ? "Full Assist"
                                        : (settings.aimAssist == app::AimAssistMode::Amateur
                                               ? "Amateur"
                                               : "Pro (No Line)");
            ImGui::Text("%d FPS  |  %s", fps, assistStr);
            if (settings.proFreeStroke) {
                ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.25f, 1.0f), "Pro Free-Stroke ON");
            }
        }
        ImGui::End();
    }

    // -----------------------------------------------------------------------
    // 5. BOTTOM-LEFT CAMERA SWITCHER & TOUCHPAD/MOUSE QUICK GUIDE
    // -----------------------------------------------------------------------
    ImGui::SetNextWindowPos(ImVec2(14.0f, io.DisplaySize.y - 88.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(710.0f, 74.0f), ImGuiCond_Always);
    if (ImGui::Begin("##BottomBar", nullptr, fixedFlags)) {
        auto camBtn = [&](const char* label, input::CameraView v) {
            bool active = (activeView == v);
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.58f, 0.22f, 1.0f));
            if (ImGui::SmallButton(label)) {
                actions.switchCamera = true;
                actions.selectedCamera = v;
            }
            if (active) ImGui::PopStyleColor();
        };
        camBtn("[1] Cue POV", input::CameraView::CueAimPOV);
        ImGui::SameLine();
        camBtn("[2] Orbit", input::CameraView::FreeOrbit);
        ImGui::SameLine();
        camBtn("[3] Overhead", input::CameraView::Overhead);

        ImGui::Separator();
        if (frame.phase == TurnPhase::PlaceCueInD) {
            ImGui::TextColored(ImVec4(0.96f, 0.84f, 0.36f, 1.0f),
                               "Move cursor in D (or Arrows) -> Click or Enter to place cue ball");
        } else {
            ImGui::TextDisabled("Aim: RMB/Q/E/A/D | Height: RMB Up/Dn | Zoom: W/S | Micro: Scroll/Arrows | Stroke: LMB/Space");
        }
    }
    ImGui::End();

    return actions;
}

} // namespace snooker::ui
