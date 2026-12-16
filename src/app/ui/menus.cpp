#include "app/ui/menus.hpp"

#include <imgui.h>

#include <cstring>

namespace snooker::ui {

Menus::Menus() = default;

bool Menus::isAnyModalOpen(const MatchController& match) const {
    if (showMainMenu_ || showSettings_ || showControlsHelp_) return true;
    TurnPhase p = match.frame().phase;
    return p == TurnPhase::FoulDecision || p == TurnPhase::FrameOver || p == TurnPhase::MatchOver;
}

MenuActions Menus::draw(const MatchController& match, app::AppSettings& settings) {
    MenuActions actions{};
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 center(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    const FrameState& frame = match.frame();

    // -----------------------------------------------------------------------
    // 1. WPBSA FOUL & A MISS DECISION MODAL (Local 2-Player)
    // -----------------------------------------------------------------------
    if (frame.phase == TurnPhase::FoulDecision && !showMainMenu_) {
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(480.0f, 0.0f), ImGuiCond_Always);
        if (ImGui::Begin("WPBSA Referee Decision - Foul Committed", nullptr,
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse)) {
            const auto& f = frame.lastFoul;
            const auto& names = match.config().playerNames;
            int nonOffender = 1 - f.offenderPlayer;

            ImGui::TextColored(ImVec4(0.98f, 0.42f, 0.36f, 1.0f), "%s", f.reason.c_str());
            ImGui::Text("Penalty awarded: +%d points to %s", f.penaltyPoints, names[nonOffender].c_str());

            if (f.twoMissWarning) {
                ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.16f, 1.0f),
                                   "REFEREE WARNING: 2nd consecutive un-snookered miss (3rd forfeits frame!)");
            }
            if (f.freeBallAvailable) {
                ImGui::TextColored(ImVec4(0.45f, 0.94f, 0.55f, 1.0f),
                                   "FREE BALL AVAILABLE: %s is snookered and may nominate any ball!",
                                   names[nonOffender].c_str());
            }

            ImGui::Separator();
            ImGui::Text("%s, choose how to proceed:", names[nonOffender].c_str());

            if (ImGui::Button(f.freeBallAvailable
                                  ? "Play From Here (With FREE BALL)"
                                  : (f.cueInOff ? "Play From the D (Ball in Hand)" : "Play From Here"),
                              ImVec2(-1.0f, 32.0f))) {
                actions.resolveFoul = true;
                actions.foulChoice = FoulChoice::PlayFromHere;
            }

            if (ImGui::Button(f.cueInOff ? "Make Opponent Play From the D" : "Make Opponent Play From Here",
                              ImVec2(-1.0f, 32.0f))) {
                actions.resolveFoul = true;
                actions.foulChoice = FoulChoice::MakeOpponentPlay;
            }

            if (f.isMissEligible) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.42f, 0.14f, 1.0f));
                if (ImGui::Button("FOUL & A MISS - Restore Exact Positions & Make Opponent Replay",
                                  ImVec2(-1.0f, 34.0f))) {
                    actions.resolveFoul = true;
                    actions.foulChoice = FoulChoice::RestoreAndReplay;
                }
                ImGui::PopStyleColor();
            }
        }
        ImGui::End();
    }

    // -----------------------------------------------------------------------
    // 2. FRAME OVER / MATCH OVER MODAL
    // -----------------------------------------------------------------------
    if ((frame.phase == TurnPhase::FrameOver || frame.phase == TurnPhase::MatchOver) && !showMainMenu_) {
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(430.0f, 0.0f), ImGuiCond_Always);
        const char* title = (frame.phase == TurnPhase::MatchOver) ? "Match Complete" : "Frame Complete";
        if (ImGui::Begin(title, nullptr,
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse)) {
            const auto& names = match.config().playerNames;
            ImGui::TextColored(ImVec4(0.94f, 0.80f, 0.36f, 1.0f), "%s", frame.statusBanner.c_str());
            ImGui::Separator();
            ImGui::Text("%s: %d pts  (Highest Break: %d)",
                        names[0].c_str(), frame.scores[0], frame.highestBreak[0]);
            if (match.config().mode == GameMode::Local2Player) {
                ImGui::Text("%s: %d pts  (Highest Break: %d)",
                            names[1].c_str(), frame.scores[1], frame.highestBreak[1]);
                ImGui::Text("Match Score (Best of %d):  %d - %d",
                            match.config().bestOfFrames, match.framesWon()[0], match.framesWon()[1]);
            }
            ImGui::Separator();

            if (frame.phase == TurnPhase::FrameOver) {
                if (ImGui::Button("Start Next Frame", ImVec2(-1.0f, 34.0f))) {
                    actions.nextFrame = true;
                }
            }
            if (ImGui::Button("Main Menu", ImVec2(-1.0f, 30.0f))) {
                showMainMenu_ = true;
            }
        }
        ImGui::End();
    }

    // -----------------------------------------------------------------------
    // 3. MAIN / PAUSE MENU
    // -----------------------------------------------------------------------
    if (showMainMenu_) {
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(460.0f, 0.0f), ImGuiCond_Always);
        if (ImGui::Begin("CLASSIC SNOOKER CLUB - WPBSA 3D", nullptr,
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse)) {
            ImGui::TextColored(ImVec4(0.92f, 0.78f, 0.38f, 1.0f),
                               "Official 12ft International Competition Snooker");
            ImGui::TextDisabled("3569 x 1778 mm slate | 52.5 mm balls | Full WPBSA Rules");
            ImGui::Separator();

            ImGui::RadioButton("Solo Practice", &setupModeIdx_, 0);
            ImGui::SameLine();
            ImGui::RadioButton("Local 2-Player (Pass & Play)", &setupModeIdx_, 1);

            if (setupModeIdx_ == 0) {
                const char* drills[] = {"Standard 15-Red Rack", "Line-Up Century Drill", "Colors Clearance Drill"};
                ImGui::Combo("Practice Drill", &setupDrillIdx_, drills, 3);
            } else {
                const char* bestOfOpts[] = {"Single Frame (Bo1)", "Best of 3 Frames", "Best of 5 Frames", "Best of 7 Frames"};
                ImGui::Combo("Match Format", &setupBestOfIdx_, bestOfOpts, 4);
                ImGui::InputText("Player 1 Name", p1NameBuf_, sizeof(p1NameBuf_));
                ImGui::InputText("Player 2 Name", p2NameBuf_, sizeof(p2NameBuf_));
            }

            if (ImGui::Button("Start New Game", ImVec2(-1.0f, 36.0f))) {
                MatchConfig cfg{};
                cfg.mode = (setupModeIdx_ == 0) ? GameMode::SoloPractice : GameMode::Local2Player;
                cfg.practiceDrill = static_cast<PracticeDrill>(setupDrillIdx_);
                constexpr int kBestOf[] = {1, 3, 5, 7};
                cfg.bestOfFrames = kBestOf[setupBestOfIdx_];
                cfg.playerNames[0] = (std::strlen(p1NameBuf_) > 0) ? p1NameBuf_ : "Player 1";
                cfg.playerNames[1] = (std::strlen(p2NameBuf_) > 0) ? p2NameBuf_ : "Player 2";

                actions.startMatch = true;
                actions.newMatchConfig = cfg;
                showMainMenu_ = false;
            }

            if (ImGui::Button("Resume Current Table", ImVec2(-1.0f, 30.0f))) {
                showMainMenu_ = false;
            }

            if (match.config().mode == GameMode::Local2Player &&
                frame.phase != TurnPhase::FrameOver && frame.phase != TurnPhase::MatchOver) {
                if (ImGui::Button("Concede Current Frame", ImVec2(-1.0f, 28.0f))) {
                    actions.concedeFrame = true;
                    showMainMenu_ = false;
                }
            }

            ImGui::Separator();
            if (ImGui::Button("Settings & Touchpad Tuning", ImVec2(215.0f, 28.0f))) {
                showSettings_ = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Controls Guide", ImVec2(215.0f, 28.0f))) {
                showControlsHelp_ = true;
            }

            if (ImGui::Button("Quit Application", ImVec2(-1.0f, 28.0f))) {
                actions.quitApp = true;
            }
        }
        ImGui::End();
    }

    // -----------------------------------------------------------------------
    // 4. SETTINGS MODAL (Aim Assist, Pro Free-Stroke, Touchpad, Potato-PC Graphics)
    // -----------------------------------------------------------------------
    if (showSettings_) {
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(470.0f, 0.0f), ImGuiCond_Always);
        if (ImGui::Begin("Settings - Gameplay, Touchpad & Performance", &showSettings_,
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse)) {
            int assist = static_cast<int>(settings.aimAssist);
            const char* assistOpts[] = {
                "Full Assist (Ghost Ball + Object & Tangent Lines)",
                "Amateur (Short Cue Line Only)",
                "Pro / Simulation (No Aiming Line)"
            };
            if (ImGui::Combo("Aiming Assistance", &assist, assistOpts, 3)) {
                settings.aimAssist = static_cast<app::AimAssistMode>(assist);
            }

            ImGui::Checkbox("Pro Free-Stroke (Horizontal stroke drift shifts aim/side)", &settings.proFreeStroke);
            ImGui::SliderFloat("Stroke Sensitivity (Raise for Touchpad)", &settings.strokeSensitivity, 0.4f, 2.5f, "%.2fx");
            ImGui::SliderFloat("Aim Rotation Sensitivity", &settings.aimSensitivity, 0.3f, 2.0f, "%.2fx");
            ImGui::SliderFloat("Micro-Aim Step (Scroll / Arrows)", &settings.microAimStepDeg, 0.02f, 0.30f, "%.2f deg");

            ImGui::Separator();
            int qual = static_cast<int>(settings.quality);
            const char* qualOpts[] = {"Low (Ultra Potato PC)", "Medium (Classic Club)", "High (Crisp Spheres)"};
            if (ImGui::Combo("Graphics Quality", &qual, qualOpts, 3)) {
                settings.quality = static_cast<app::GraphicsQuality>(qual);
            }

            int fpsMode = static_cast<int>(settings.fpsCap);
            const char* fpsOpts[] = {"VSync", "60 FPS", "120 FPS", "144 FPS", "Uncapped"};
            if (ImGui::Combo("Frame Rate Cap", &fpsMode, fpsOpts, 5)) {
                settings.fpsCap = static_cast<app::FpsCapMode>(fpsMode);
                actions.applyDisplaySettings = true;
            }
            ImGui::Checkbox("Show FPS & Mode Counter", &settings.showFpsCounter);

            ImGui::Separator();
            if (ImGui::Button("Close Settings", ImVec2(-1.0f, 30.0f))) {
                showSettings_ = false;
            }
        }
        ImGui::End();
    }

    // -----------------------------------------------------------------------
    // 5. CONTROLS REFERENCE MODAL
    // -----------------------------------------------------------------------
    if (showControlsHelp_) {
        ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(520.0f, 0.0f), ImGuiCond_Always);
        if (ImGui::Begin("Mouse & Touchpad Controls Guide", &showControlsHelp_,
                         ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse)) {
            ImGui::BulletText("Coarse Aim: Right-Click drag OR Q/E/A/D (Hold Shift for 12%% fine aim)");
            ImGui::BulletText("Micro-Adjust Aim: Scroll Wheel (or 2-finger scroll) OR Left/Right Arrows");
            ImGui::BulletText("  -> Works EVEN DURING the Pull-Back stroke phase!");
            ImGui::BulletText("Cue Elevation: Up/Down Arrows OR Shift + Scroll Wheel");
            ImGui::BulletText("Mouse Stroke: Hold Left-Click -> pull back -> push forward to strike");
            ImGui::BulletText("Touchpad Stroke: Press Space -> swipe back -> push forward to strike");
            ImGui::BulletText("Cancel Stroke: Right-Click, Space (toggle mode), or Esc");
            ImGui::BulletText("Cue Tip Spin: Drag 2D cue ball (bottom-right) OR Alt + W/A/S/D (Alt+X center)");
            ImGui::BulletText("Cameras: [1] Cue Aim POV  |  [2] Free 3D Orbit  |  [3] Overhead");
            ImGui::BulletText("Color Nomination: Auto-nominated by aim; press 2-7 to override");
            ImGui::BulletText("Solo Practice: [Z] Undo  |  [R] Retry Shot  |  [M] Drag Any Ball");
            ImGui::Separator();
            if (ImGui::Button("Close", ImVec2(-1.0f, 28.0f))) {
                showControlsHelp_ = false;
            }
        }
        ImGui::End();
    }

    return actions;
}

} // namespace snooker::ui
