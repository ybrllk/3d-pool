#include "app/ui/menus.hpp"

#include "app/branding.hpp"
#include "app/ui/hud_layout.hpp"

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

namespace {

ImU32 col(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

void centredText(ImDrawList* dl, ImFont* font, float size, ImVec2 c, ImU32 colour, const char* text) {
    const ImVec2 ts = font->CalcTextSizeA(size, 1e9f, 0.0f, text);
    dl->AddText(font, size, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), colour, text);
}

// The game's ball on each card: the 8, the 9 (yellow stripe) and a snooker red.
void drawModeBall(ImDrawList* dl, ImFont* font, ImVec2 c, float r, GameRulesetType mode) {
    dl->AddCircleFilled(ImVec2(c.x + r * 0.10f, c.y + r * 0.16f), r * 1.02f, col(0, 0, 0, 90), 40); // Shadow
    if (mode == GameRulesetType::Heyball) {
        dl->AddCircleFilled(c, r, col(20, 20, 23), 40);
    } else if (mode == GameRulesetType::NineBall) {
        dl->AddCircleFilled(c, r, col(242, 238, 228), 40);
        dl->PushClipRect(ImVec2(c.x - r, c.y - r * 0.56f), ImVec2(c.x + r, c.y + r * 0.56f), true);
        dl->AddCircleFilled(c, r, col(240, 190, 40), 40);
        dl->PopClipRect();
    } else {
        dl->AddCircleFilled(c, r, col(178, 26, 30), 40);
    }
    if (mode != GameRulesetType::Snooker) {
        dl->AddCircleFilled(c, r * 0.46f, col(246, 243, 236), 32);
        centredText(dl, font, r * 0.62f, c, col(24, 22, 20), mode == GameRulesetType::Heyball ? "8" : "9");
    }
    dl->AddCircleFilled(ImVec2(c.x - r * 0.38f, c.y - r * 0.42f), r * 0.20f, col(255, 255, 255, 70), 20);
}

} // namespace

MenuActions Menus::drawStart(StartChoice& c, const ImGuiRaylibBackend& gui) {
    MenuActions a{};
    const float s = gui.scale();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const StartMenuLayout L = startMenuLayout(disp.x, disp.y, s);
    ImFont* body = gui.body() ? gui.body() : ImGui::GetFont();
    ImFont* display = gui.display() ? gui.display() : body;

    // A dark wash behind the column that fades out toward the table on the right
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const float solid = L.x + L.width + 40.0f * s;
    const float fade = 260.0f * s;
    bg->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(solid, disp.y), col(7, 8, 10, 228));
    bg->AddRectFilledMultiColor(ImVec2(solid, 0.0f), ImVec2(solid + fade, disp.y), col(7, 8, 10, 228),
                                col(7, 8, 10, 0), col(7, 8, 10, 0), col(7, 8, 10, 228));

    ImGui::SetNextWindowPos(ImVec2(L.x, L.y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(L.width, 0.0f), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * s, L.gap));
    if (ImGui::Begin("##start", nullptr,
                     kPanelFlags | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoScrollbar)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float W = L.width;

        // Title
        {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float ts = (L.compact ? 50.0f : 64.0f) * s;
            dl->AddText(display, ts, p, col(244, 236, 218), app::brand::kTitle);
            dl->AddText(body, 13.0f * s, ImVec2(p.x + 3.0f * s, p.y + ts + 4.0f * s), col(222, 184, 110),
                        app::brand::kTagline);
            ImGui::Dummy(ImVec2(W, L.titleH - L.gap));
        }

        // Game cards
        const GameRulesetType modes[3] = {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::Snooker};
        const char* names[3] = {rulesetDisplayName(modes[0]), rulesetDisplayName(modes[1]), rulesetDisplayName(modes[2])};
        for (int i = 0; i < 3; ++i) {
            ImGui::PushID(i);
            const ImVec2 p0 = ImGui::GetCursorScreenPos();
            const ImVec2 p1(p0.x + W, p0.y + L.cardH);
            if (ImGui::InvisibleButton("card", ImVec2(W, L.cardH))) c.mode = modes[i];
            const bool hov = ImGui::IsItemHovered();
            const bool sel = c.mode == modes[i];
            const float rr = 12.0f * s;
            dl->AddRectFilled(p0, p1, sel ? col(40, 32, 18, 240) : (hov ? col(30, 32, 36, 236) : col(17, 19, 22, 226)), rr);
            dl->AddRect(p0, p1, sel ? col(222, 184, 110) : col(255, 255, 255, hov ? 50 : 24), rr, 0,
                        sel ? 1.6f * s : 1.0f);
            const float r = std::min(26.0f * s, L.cardH * 0.32f);
            const ImVec2 bc(p0.x + 22.0f * s + r, p0.y + L.cardH * 0.5f);
            drawModeBall(dl, body, bc, r, modes[i]);
            const float tx = bc.x + r + 20.0f * s;
            const float nameSize = (L.compact ? 22.0f : 26.0f) * s;
            const float blurbSize = 13.0f * s;
            const float blockH = nameSize + 4.0f * s + blurbSize;
            const float ty = p0.y + (L.cardH - blockH) * 0.5f;
            dl->AddText(display, nameSize, ImVec2(tx, ty), sel ? col(244, 214, 150) : col(232, 228, 218), names[i]);
            dl->AddText(body, blurbSize, ImVec2(tx, ty + nameSize + 4.0f * s), col(160, 154, 140), modeBlurb(modes[i]));
            if (sel) centredText(dl, body, 18.0f * s, ImVec2(p1.x - 26.0f * s, bc.y), col(222, 184, 110), ">");
            ImGui::PopID();
        }
        ImGui::Dummy(ImVec2(W, 0.0f));

        // Options
        heading("OPPONENT");
        int play = c.play == PlayMode::Local2Player ? 0 : (c.play == PlayMode::VsAI ? 1 : 2);
        const char* plays[] = {"2 Players", "vs AI", "Practice"};
        if (segmented("play", play, plays, 3, W))
            c.play = play == 0 ? PlayMode::Local2Player : (play == 1 ? PlayMode::VsAI : PlayMode::FreePractice);
        if (c.play == PlayMode::VsAI) {
            heading("AI LEVEL");
            int ai = static_cast<int>(c.ai);
            const char* ais[] = {"Easy", "Medium", "Pro"};
            if (segmented("ai", ai, ais, 3, W)) c.ai = static_cast<AIDifficulty>(ai);
        } else if (c.mode == GameRulesetType::Snooker) {
            heading("TABLE");
            int t = static_cast<int>(c.table);
            const char* tables[] = {"9-ft", "Full-size 12-ft"};
            if (segmented("table", t, tables, 2, W)) c.table = static_cast<TableSizeOption>(t);
        }
        heading("POCKETS");
        {
            int pk = static_cast<int>(c.pockets);
            const char* pks[] = {"Pro  85 mm", "Club  100 mm", "Standard  114 mm"};
            if (segmented("pockets", pk, pks, 3, W)) c.pockets = static_cast<PocketSize>(pk);
        }
        if (c.play != PlayMode::FreePractice) {
            heading("MATCH");
            int bo = c.bestOf == 1 ? 0 : (c.bestOf == 3 ? 1 : (c.bestOf == 5 ? 2 : 3));
            const char* bos[] = {"1 frame", "Best of 3", "Best of 5", "Best of 9"};
            if (segmented("bestof", bo, bos, 4, W)) c.bestOf = bo == 0 ? 1 : (bo == 1 ? 3 : (bo == 2 ? 5 : 9));
            if (c.mode != GameRulesetType::Snooker) ImGui::Checkbox("45 s shot clock  (one 30 s extension a rack)", &c.shotClock);
        }

        // PLAY
        ImGui::Dummy(ImVec2(W, 2.0f * s));
        {
            const ImVec2 p0 = ImGui::GetCursorScreenPos();
            const ImVec2 p1(p0.x + W, p0.y + L.playH);
            if (ImGui::InvisibleButton("play", ImVec2(W, L.playH))) a.startMatch = true;
            const bool hov = ImGui::IsItemHovered();
            dl->AddRectFilled(p0, p1, hov ? col(236, 200, 128) : col(222, 184, 110), 12.0f * s);
            centredText(dl, display, (L.compact ? 26.0f : 30.0f) * s, ImVec2((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f),
                        col(26, 20, 10), "PLAY");
            const char* enter = "Enter";
            const ImVec2 es = body->CalcTextSizeA(12.0f * s, 1e9f, 0.0f, enter);
            dl->AddText(body, 12.0f * s, ImVec2(p1.x - es.x - 18.0f * s, (p0.y + p1.y) * 0.5f - es.y * 0.5f),
                        col(26, 20, 10, 150), enter);
        }

        // Footer
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.08f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.72f, 0.69f, 0.62f, 1.0f));
        if (ImGui::Button("Controls")) a.showControls = true;
        ImGui::SameLine();
        if (ImGui::Button("Quit")) a.quit = true;
        ImGui::PopStyleColor(3);
        if (ImGui::IsKeyPressed(ImGuiKey_Enter)) a.startMatch = true;
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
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
            {"Q  ·  Shift + Q", "Chinese 8-Ball: change the called pocket"},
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
