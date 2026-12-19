#include "app/ui/menus.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>

namespace snooker::ui {

namespace {

bool segmented(const char* id, int& value, const char* const* labels, int count, float width) {
    bool changed = false;
    ImGui::PushID(id);
    const float w = (width - ImGui::GetStyle().ItemSpacing.x * static_cast<float>(count - 1)) / static_cast<float>(count);
    for (int i = 0; i < count; ++i) {
        if (i > 0) ImGui::SameLine();
        const bool sel = value == i;
        if (sel) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.70f, 0.40f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.92f, 0.77f, 0.47f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.08f, 0.07f, 0.05f, 1.0f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.17f, 0.19f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.25f, 0.28f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_Text));
        }
        if (ImGui::Button(labels[i], ImVec2(w, 0.0f)) && !sel) {
            value = i;
            changed = true;
        }
        ImGui::PopStyleColor(3);
    }
    ImGui::PopID();
    return changed;
}

void heading(const char* text) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.87f, 0.72f, 0.43f, 1.0f), "%s", text);
}

void centreNext(ImVec2 size) {
    const ImVec2 d = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(d.x * 0.5f, d.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
}

constexpr ImGuiWindowFlags kPanelFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse;

} // namespace

MenuActions Menus::drawStart(StartChoice& c, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const float s = gui.scale();
    const float W = 560.0f * s;
    centreNext(ImVec2(W, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.88f);
    if (ImGui::Begin("##start", nullptr, kPanelFlags | ImGuiWindowFlags_AlwaysAutoResize)) {
        if (gui.display()) ImGui::PushFont(gui.display());
        ImGui::TextUnformatted("3D POOL");
        if (gui.display()) ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextDisabled("JOY Q8 Gold-Leg  ·  Tournament Edition");
        ImGui::Separator();
        const float inner = W - ImGui::GetStyle().WindowPadding.x * 2.0f;

        heading("GAME");
        int mode = static_cast<int>(c.mode);
        const char* modes[] = {"Heyball", "9-Ball", "Snooker"};
        if (segmented("mode", mode, modes, 3, inner)) c.mode = static_cast<GameRulesetType>(mode);

        heading("PLAY");
        // Display order: 2 Players, vs AI, Practice (enum order differs)
        int play = c.play == PlayMode::Local2Player ? 0 : (c.play == PlayMode::VsAI ? 1 : 2);
        const char* plays[] = {"2 Players", "vs AI", "Free Practice"};
        if (segmented("play", play, plays, 3, inner))
            c.play = play == 0 ? PlayMode::Local2Player : (play == 1 ? PlayMode::VsAI : PlayMode::FreePractice);

        if (c.play == PlayMode::VsAI) {
            heading("AI LEVEL");
            int ai = static_cast<int>(c.ai);
            const char* ais[] = {"Easy", "Medium", "Pro"};
            if (segmented("ai", ai, ais, 3, inner)) c.ai = static_cast<AIDifficulty>(ai);
        }
        if (c.mode == GameRulesetType::Snooker) {
            heading("TABLE");
            int t = static_cast<int>(c.table);
            const char* tables[] = {"JOY Q8 9-ft", "WPBSA 12-ft"};
            if (segmented("table", t, tables, 2, inner)) c.table = static_cast<TableSizeOption>(t);
        }
        if (c.play != PlayMode::FreePractice) {
            heading("MATCH");
            int bo = c.bestOf == 1 ? 0 : (c.bestOf == 3 ? 1 : (c.bestOf == 5 ? 2 : 3));
            const char* bos[] = {"Best of 1", "Best of 3", "Best of 5", "Best of 9"};
            if (segmented("bestof", bo, bos, 4, inner)) c.bestOf = bo == 0 ? 1 : (bo == 1 ? 3 : (bo == 2 ? 5 : 9));
            if (c.mode != GameRulesetType::Snooker) ImGui::Checkbox("45 s shot clock (one 30 s extension per rack)", &c.shotClock);
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button("START", ImVec2(inner * 0.62f, 46.0f * s))) a.startMatch = true;
        ImGui::SameLine();
        if (ImGui::Button("Controls", ImVec2(inner * 0.19f, 46.0f * s))) a.showControls = true;
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.30f, 0.12f, 0.10f, 0.9f));
        if (ImGui::Button("Quit", ImVec2(-1.0f, 46.0f * s))) a.quit = true;
        ImGui::PopStyleColor();
        if (ImGui::IsKeyPressed(ImGuiKey_Enter)) a.startMatch = true;
    }
    ImGui::End();
    return a;
}

void Menus::settingsBody(app::AppSettings& st, bool fullscreen, MenuActions& a) {
    const float inner = ImGui::GetContentRegionAvail().x;
    heading("GRAPHICS");
    int q = static_cast<int>(st.quality);
    const char* qs[] = {"Low", "Medium", "High", "Ultra"};
    if (segmented("quality", q, qs, 4, inner)) {
        st.quality = static_cast<app::GraphicsQuality>(q);
        a.qualityChanged = a.settingsChanged = true;
    }
    if (ImGui::Button(fullscreen ? "Switch to Windowed  (F)" : "Borderless Fullscreen  (F)", ImVec2(inner, 0))) {
        a.displayToggle = true;
    }
    int fps = static_cast<int>(st.fpsCap);
    const char* fpss[] = {"VSync", "60", "120", "144", "Max"};
    ImGui::TextDisabled("Frame rate");
    if (segmented("fps", fps, fpss, 5, inner)) {
        st.fpsCap = static_cast<app::FpsCapMode>(fps);
        a.fpsChanged = a.settingsChanged = true;
    }
    if (ImGui::Checkbox("Show FPS", &st.showFps)) a.settingsChanged = true;

    heading("AIM & STROKE");
    int aim = static_cast<int>(st.aimAssist);
    const char* aims[] = {"Full", "Short", "Pro (Off)"};
    if (segmented("aim", aim, aims, 3, inner)) {
        st.aimAssist = static_cast<app::AimAssistMode>(aim);
        a.settingsChanged = true;
    }
    int stroke = static_cast<int>(st.stroke);
    const char* strokes[] = {"Pull-Back & Release", "Velocity Push-Through"};
    if (segmented("stroke", stroke, strokes, 2, inner)) {
        st.stroke = static_cast<app::StrokeStyle>(stroke);
        a.settingsChanged = true;
    }
    ImGui::SetNextItemWidth(inner * 0.6f);
    if (ImGui::SliderFloat("Stroke sensitivity", &st.strokeSensitivity, 0.4f, 2.5f, "%.2f")) a.settingsChanged = true;
    ImGui::SetNextItemWidth(inner * 0.6f);
    if (ImGui::SliderFloat("Aim sensitivity", &st.aimSensitivity, 0.3f, 2.0f, "%.2f")) a.settingsChanged = true;
    ImGui::SetNextItemWidth(inner * 0.6f);
    if (ImGui::SliderFloat("Micro-aim step", &st.microAimStepDeg, 0.01f, 0.30f, "%.2f°")) a.settingsChanged = true;

    heading("CAMERA");
    ImGui::SetNextItemWidth(inner * 0.6f);
    if (ImGui::SliderFloat("Smoothing", &st.cameraDamping, 2.0f, 30.0f, "%.0f")) a.settingsChanged = true;
    ImGui::SetNextItemWidth(inner * 0.6f);
    if (ImGui::SliderFloat("Field of view", &st.fieldOfView, 30.0f, 75.0f, "%.0f°")) a.settingsChanged = true;
    if (ImGui::Checkbox("Pull back after the shot", &st.shotOverview)) a.settingsChanged = true;
    ImGui::SameLine();
    if (ImGui::Checkbox("Ball trails", &st.ballTrails)) a.settingsChanged = true;

    heading("AUDIO");
    if (ImGui::Checkbox("Mute (M)", &st.muted)) a.settingsChanged = true;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(inner * 0.5f);
    if (ImGui::SliderFloat("Volume", &st.masterVolume, 0.0f, 1.0f, "%.2f")) a.settingsChanged = true;
}

MenuActions Menus::drawPause(app::AppSettings& settings, bool fullscreen, bool canConcede, bool replayAvailable,
                             const char* cameraName, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const float s = gui.scale();
    const ImVec2 d = ImGui::GetIO().DisplaySize;
    const float W = std::min(440.0f * s, d.x * 0.9f);
    // Drawer docked to the right edge, full height
    ImGui::SetNextWindowPos(ImVec2(d.x, 0.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(W, d.y), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.94f);
    if (ImGui::Begin("##pause", nullptr, kPanelFlags)) {
        if (gui.display()) ImGui::PushFont(gui.display());
        ImGui::TextUnformatted("PAUSED");
        if (gui.display()) ImGui::PopFont();
        ImGui::Separator();
        const float inner = ImGui::GetContentRegionAvail().x;
        if (ImGui::Button("Resume  (Esc)", ImVec2(inner, 40.0f * s))) a.resume = true;
        if (ImGui::Button("Restart Rack", ImVec2(inner * 0.5f - 4.0f, 0))) a.restartFrame = true;
        ImGui::SameLine();
        ImGui::BeginDisabled(!canConcede);
        if (ImGui::Button("Concede Frame", ImVec2(-1.0f, 0))) a.concede = true;
        ImGui::EndDisabled();
        if (ImGui::Button("Controls  (H)", ImVec2(inner * 0.5f - 4.0f, 0))) a.showControls = true;
        ImGui::SameLine();
        if (ImGui::Button("Main Menu", ImVec2(-1.0f, 0))) a.mainMenu = true;
        // Quick actions that used to sit on the HUD
        const float third = (inner - 8.0f) / 3.0f;
        ImGui::BeginDisabled(!replayAvailable);
        if (ImGui::Button("Replay  (R)", ImVec2(third, 0))) a.replay = true;
        ImGui::EndDisabled();
        ImGui::SameLine(0.0f, 4.0f);
        char cam[48];
        std::snprintf(cam, sizeof(cam), "%s  (C)", cameraName);
        if (ImGui::Button(cam, ImVec2(third, 0))) a.cycleCamera = true;
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::Button(settings.muted ? "Sound Off  (M)" : "Sound On  (M)", ImVec2(-1.0f, 0))) a.mute = true;
        ImGui::Separator();
        if (ImGui::BeginChild("##settings", ImVec2(0, -50.0f * s))) settingsBody(settings, fullscreen, a);
        ImGui::EndChild();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.30f, 0.12f, 0.10f, 0.9f));
        if (ImGui::Button("Quit Game", ImVec2(-1.0f, 36.0f * s))) a.quit = true;
        ImGui::PopStyleColor();
    }
    ImGui::End();
    return a;
}

void Menus::drawControls(bool* open, const ImGuiRaylibBackend& gui) {
    const float s = gui.scale();
    centreNext(ImVec2(640.0f * s, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.95f);
    if (ImGui::Begin("Controls", open, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                                           ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove)) {
        struct Row {
            const char* key;
            const char* what;
        };
        const Row rows[] = {
            {"Mouse move", "Aim, a full 360 (Cue view, cursor hidden) / point to aim (Top-Down, Orbit)"},
            {"Hold Alt", "Show the cursor to use the spin dial and buttons"},
            {"Scroll  ·  Left / Right", "Micro-aim, live even while pulled back"},
            {"Shift", "0.15x precision aiming"},
            {"Shift + Scroll  ·  Up / Down", "Cue elevation"},
            {"Hold LMB, draw back", "Stroke: release to shoot (Pull-Back & Release)"},
            {"", "Push forward through the ball (Velocity Push-Through)"},
            {"Space", "Touchpad stroke: press, glide back, press again"},
            {"RMB  ·  Esc  ·  Cancel button", "Cancel an armed stroke"},
            {"W A S D  ·  Spin dial", "Tip offset (spin); red ring = miscue risk"},
            {"RMB drag", "Orbit (Free Orbit) / eye height (Cue view)"},
            {"Ctrl + Scroll", "Zoom (Cue view); plain scroll zooms in Free Orbit"},
            {"1  2  3  4  ·  C", "Cue Aim · Free Orbit · Top-Down · Shot Follow"},
            {"Tab", "Aim assist: Full / Short / Pro"},
            {"R", "Instant replay (0.5x / 1x)"},
            {"Ctrl + LMB drag", "Practice: move any ball"},
            {"U  ·  T", "Practice: undo / retry shot"},
            {"E  ·  P", "Shot-clock extension  ·  9-Ball push-out"},
            {"F  ·  F11  ·  Alt+Enter", "Borderless fullscreen"},
            {"F3", "Performance readout (GPU, frame times)"},
            {"Mouse  ·  arrows  ·  Shift", "Ball in hand: move the cue ball (Shift = fine)"},
            {"M", "Mute"},
            {"Esc", "Pause & settings"},
        };
        if (ImGui::BeginTable("##keys", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
            ImGui::TableSetupColumn("key", ImGuiTableColumnFlags_WidthFixed, 230.0f * s);
            ImGui::TableSetupColumn("what", ImGuiTableColumnFlags_WidthStretch);
            for (const auto& r : rows) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextColored(ImVec4(0.92f, 0.78f, 0.48f, 1.0f), "%s", r.key);
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(r.what);
            }
            ImGui::EndTable();
        }
    }
    ImGui::End();
}

MenuActions Menus::drawDecision(const DecisionModel& d, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const float s = gui.scale();
    centreNext(ImVec2(500.0f * s, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.94f);
    if (ImGui::Begin("##decision", nullptr, kPanelFlags | ImGuiWindowFlags_AlwaysAutoResize)) {
        const float inner = 500.0f * s - ImGui::GetStyle().WindowPadding.x * 2.0f;
        auto title = [&](const char* t) {
            if (gui.display()) ImGui::PushFont(gui.display());
            ImGui::TextUnformatted(t);
            if (gui.display()) ImGui::PopFont();
            ImGui::Separator();
        };
        switch (d.phase) {
            case TurnPhase::FoulDecision: {
                title("FOUL");
                ImGui::TextWrapped("%s", d.foulReason.c_str());
                if (d.penalty > 0) ImGui::Text("%d points to the opponent.", d.penalty);
                if (d.freeBall) ImGui::TextColored(ImVec4(0.6f, 0.9f, 0.7f, 1.0f), "Free ball available.");
                ImGui::Spacing();
                ImGui::Text("%s, your choice:", d.deciderName.c_str());
                if (ImGui::Button("Play from here", ImVec2(inner, 0))) {
                    a.foulChoiceMade = true;
                    a.foulChoice = FoulChoice::PlayFromHere;
                }
                if (ImGui::Button("Make opponent play again", ImVec2(inner, 0))) {
                    a.foulChoiceMade = true;
                    a.foulChoice = FoulChoice::MakeOpponentPlay;
                }
                if (d.replayAvailable && ImGui::Button("Foul & a miss: restore and replay", ImVec2(inner, 0))) {
                    a.foulChoiceMade = true;
                    a.foulChoice = FoulChoice::RestoreAndReplay;
                }
                break;
            }
            case TurnPhase::PushOutDecision: {
                title("PUSH-OUT");
                ImGui::TextWrapped("%s, your opponent pushed out. Take the table from here, or pass the shot back?",
                                   d.deciderName.c_str());
                if (ImGui::Button("Play from here", ImVec2(inner * 0.5f - 5.0f, 0))) {
                    a.pushOutChoiceMade = true;
                    a.pushOutPlayFromHere = true;
                }
                ImGui::SameLine();
                if (ImGui::Button("Pass it back", ImVec2(-1.0f, 0))) {
                    a.pushOutChoiceMade = true;
                    a.pushOutPlayFromHere = false;
                }
                break;
            }
            case TurnPhase::FrameOver: {
                title("FRAME OVER");
                ImGui::Text("%s wins the frame.", d.frameWinner.c_str());
                ImGui::Text("Frames  %d - %d", d.frames[0], d.frames[1]);
                if (ImGui::Button("Next Frame", ImVec2(inner, 40.0f * s))) a.nextFrame = true;
                if (ImGui::IsKeyPressed(ImGuiKey_Enter)) a.nextFrame = true;
                break;
            }
            case TurnPhase::MatchOver: {
                title("MATCH OVER");
                ImGui::Text("%s wins the match %d - %d.", d.matchWinner.c_str(), std::max(d.frames[0], d.frames[1]),
                            std::min(d.frames[0], d.frames[1]));
                if (ImGui::Button("Rematch", ImVec2(inner * 0.5f - 5.0f, 40.0f * s))) a.newMatch = true;
                ImGui::SameLine();
                if (ImGui::Button("Main Menu", ImVec2(-1.0f, 40.0f * s))) a.mainMenu = true;
                break;
            }
            default: break;
        }
    }
    ImGui::End();
    return a;
}

} // namespace snooker::ui
