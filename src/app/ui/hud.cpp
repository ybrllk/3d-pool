#include "app/ui/hud.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace snooker::ui {

namespace {

constexpr ImU32 rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = rgba(222, 184, 110);
const ImU32 kGoldDim = rgba(222, 184, 110, 90);
const ImU32 kPanel = rgba(12, 14, 17, 228);
const ImU32 kPanelActive = rgba(24, 28, 33, 240);
const ImU32 kTextDim = rgba(170, 172, 170);

ImU32 withAlpha(ImU32 c, float a) {
    const int alpha = static_cast<int>(((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(a, 0.0f, 1.0f));
    return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
}

ImU32 poolColor(int n) {
    switch ((n - 1) % 8 + 1) {
        case 1: return rgba(247, 199, 32);
        case 2: return rgba(28, 72, 196);
        case 3: return rgba(214, 38, 38);
        case 4: return rgba(104, 44, 150);
        case 5: return rgba(242, 118, 24);
        case 6: return rgba(22, 128, 64);
        case 7: return rgba(128, 30, 34);
        case 8: return rgba(18, 18, 18);
    }
    return rgba(230, 230, 230);
}

ImU32 snookerColor(BallColor c) {
    switch (c) {
        case BallColor::Cue: return rgba(245, 243, 235);
        case BallColor::Red: return rgba(200, 24, 30);
        case BallColor::Yellow: return rgba(246, 206, 30);
        case BallColor::Green: return rgba(22, 130, 60);
        case BallColor::Brown: return rgba(120, 66, 30);
        case BallColor::Blue: return rgba(30, 80, 200);
        case BallColor::Pink: return rgba(240, 140, 170);
        case BallColor::Black: return rgba(16, 16, 16);
    }
    return rgba(200, 200, 200);
}

void textCentered(ImDrawList* dl, ImFont* font, float size, ImVec2 center, ImU32 col, const char* text) {
    const ImVec2 sz = font->CalcTextSizeA(size, 1e9f, 0.0f, text);
    dl->AddText(font, size, ImVec2(center.x - sz.x * 0.5f, center.y - sz.y * 0.5f), col, text);
}

void textAt(ImDrawList* dl, ImFont* font, float size, ImVec2 p, ImU32 col, const char* text, bool rightAlign = false) {
    const ImVec2 sz = font->CalcTextSizeA(size, 1e9f, 0.0f, text);
    dl->AddText(font, size, ImVec2(rightAlign ? p.x - sz.x : p.x, p.y - sz.y * 0.5f), col, text);
}

void drawTrayBall(ImDrawList* dl, ImVec2 c, float r, const TrayBall& b, ImFont* font) {
    const ImU32 col = trayBallColor(b);
    const bool stripe = b.number >= 9 && b.number <= 15;
    if (stripe) {
        dl->AddCircleFilled(c, r, rgba(240, 238, 230), 24);
        dl->PushClipRect(ImVec2(c.x - r, c.y - r * 0.55f), ImVec2(c.x + r, c.y + r * 0.55f), true);
        dl->AddCircleFilled(c, r, col, 24);
        dl->PopClipRect();
    } else {
        dl->AddCircleFilled(c, r, col, 24);
    }
    if (b.number > 0) {
        dl->AddCircleFilled(c, r * 0.46f, rgba(250, 248, 240), 16);
        char num[4];
        std::snprintf(num, sizeof(num), "%d", b.number);
        textCentered(dl, font, r * 0.95f, c, rgba(20, 20, 20), num);
    }
    dl->AddCircle(c, r, b.highlight ? kGold : rgba(0, 0, 0, 120), 24, b.highlight ? 2.2f : 1.0f);
    // Specular glint
    dl->AddCircleFilled(ImVec2(c.x - r * 0.35f, c.y - r * 0.4f), r * 0.18f, rgba(255, 255, 255, 110), 10);
}

} // namespace

ImU32 trayBallColor(const TrayBall& b, float alpha) {
    const ImU32 c = b.number > 0 ? poolColor(b.number) : snookerColor(b.color);
    return withAlpha(c, alpha);
}

bool Hud::spinDial(const char* id, double& tipX, double& tipY, float R, bool interactive) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 c(p0.x + R + 4.0f, p0.y + R + 4.0f);
    ImGui::InvisibleButton(id, ImVec2(R * 2.0f + 8.0f, R * 2.0f + 8.0f));
    bool edited = false;
    if (interactive && ImGui::IsItemActive()) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        double x = (m.x - c.x) / R, y = -(m.y - c.y) / R;
        const double r = std::sqrt(x * x + y * y);
        if (r > 0.75) {
            x *= 0.75 / r;
            y *= 0.75 / r;
        }
        tipX = x;
        tipY = y;
        edited = true;
    }
    if (interactive && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
        tipX = tipY = 0.0;
        edited = true;
    }
    // Ball with soft shading
    dl->AddCircleFilled(ImVec2(c.x + R * 0.06f, c.y + R * 0.08f), R, rgba(0, 0, 0, 90), 48);
    dl->AddCircleFilled(c, R, rgba(236, 234, 226), 48);
    dl->AddCircleFilled(ImVec2(c.x - R * 0.18f, c.y - R * 0.22f), R * 0.72f, rgba(250, 249, 244), 48);
    // Safe / warning / miscue rings
    dl->AddCircle(c, R * 0.65f, rgba(228, 170, 40, 200), 48, 1.6f);
    dl->AddCircle(c, R * 0.75f, rgba(210, 40, 40, 210), 48, 1.8f);
    dl->AddLine(ImVec2(c.x - R * 0.9f, c.y), ImVec2(c.x + R * 0.9f, c.y), rgba(0, 0, 0, 45), 1.0f);
    dl->AddLine(ImVec2(c.x, c.y - R * 0.9f), ImVec2(c.x, c.y + R * 0.9f), rgba(0, 0, 0, 45), 1.0f);
    // Tip marker
    const double r = std::sqrt(tipX * tipX + tipY * tipY);
    const ImU32 tipCol = r > 0.65 ? rgba(226, 60, 40) : rgba(30, 110, 220);
    const ImVec2 t(c.x + static_cast<float>(tipX) * R, c.y - static_cast<float>(tipY) * R);
    dl->AddCircleFilled(t, R * 0.13f, tipCol, 20);
    dl->AddCircle(t, R * 0.13f, rgba(255, 255, 255, 220), 20, 1.5f);
    return edited;
}

void Hud::scoreboard(const HudModel& m, const ImGuiRaylibBackend& gui, float s) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImFont* big = gui.display() ? gui.display() : ImGui::GetFont();
    ImFont* body = gui.body() ? gui.body() : ImGui::GetFont();

    const float W = std::min(980.0f * s, disp.x - 24.0f);
    const float H = 64.0f * s;
    const float centerW = 210.0f * s;
    const float x0 = (disp.x - W) * 0.5f;
    const float y0 = disp.y - H - 18.0f * s;
    const float sideW = (W - centerW) * 0.5f;

    for (int i = 0; i < 2; ++i) {
        const auto& p = m.players[static_cast<std::size_t>(i)];
        const float px = i == 0 ? x0 : x0 + sideW + centerW;
        const ImVec2 a(px, y0), b(px + sideW, y0 + H);
        dl->AddRectFilled(a, b, p.active ? kPanelActive : kPanel, 8.0f * s,
                          i == 0 ? ImDrawFlags_RoundCornersLeft : ImDrawFlags_RoundCornersRight);
        if (p.active) {
            dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(b.x, a.y + 3.0f * s), kGold,
                              8.0f * s, i == 0 ? ImDrawFlags_RoundCornersTopLeft : ImDrawFlags_RoundCornersTopRight);
            // Active-turn pip
            const float pipX = i == 0 ? a.x + 14.0f * s : b.x - 14.0f * s;
            dl->AddCircleFilled(ImVec2(pipX, a.y + H * 0.34f), 4.5f * s, kGold, 12);
        }
        // Name + tag
        const float nameX = i == 0 ? a.x + 28.0f * s : b.x - 28.0f * s;
        textAt(dl, body, 21.0f * s, ImVec2(nameX, a.y + H * 0.34f), p.active ? rgba(255, 255, 255) : kTextDim,
               p.name.c_str(), i == 1);
        if (!p.tag.empty()) {
            textAt(dl, body, 14.0f * s, ImVec2(nameX, a.y + H * 0.72f), kGoldDim | IM_COL32_A_MASK, p.tag.c_str(), i == 1);
        }
        // Score box on the inner edge
        const float boxW = 74.0f * s;
        const ImVec2 sa(i == 0 ? b.x - boxW : a.x, a.y), sb(i == 0 ? b.x : a.x + boxW, b.y);
        dl->AddRectFilled(sa, sb, p.active ? rgba(222, 184, 110, 40) : rgba(255, 255, 255, 10));
        char score[16];
        std::snprintf(score, sizeof(score), "%d", p.score);
        textCentered(dl, big, 36.0f * s, ImVec2((sa.x + sb.x) * 0.5f, (sa.y + sb.y) * 0.5f),
                     p.active ? rgba(255, 236, 190) : rgba(230, 230, 226), score);
        // Ball tray (pool groups) just above the panel
        const float r = 9.0f * s;
        for (std::size_t k = 0; k < p.tray.size(); ++k) {
            const float off = (r * 2.0f + 4.0f * s) * static_cast<float>(k) + r + 6.0f * s;
            const ImVec2 bc(i == 0 ? a.x + off : b.x - off, a.y - r - 6.0f * s);
            drawTrayBall(dl, bc, r, p.tray[k], body);
        }
    }

    // Centre block: frames + mode
    const ImVec2 ca(x0 + sideW, y0 - 6.0f * s), cb(x0 + sideW + centerW, y0 + H + 6.0f * s);
    dl->AddRectFilled(ca, cb, rgba(6, 7, 9, 245), 6.0f * s);
    dl->AddRect(ca, cb, kGoldDim, 6.0f * s, 0, 1.0f);
    char frames[32];
    std::snprintf(frames, sizeof(frames), "%d  -  %d", m.players[0].frames, m.players[1].frames);
    textCentered(dl, big, 28.0f * s, ImVec2((ca.x + cb.x) * 0.5f, ca.y + (cb.y - ca.y) * 0.42f), rgba(255, 255, 255), frames);
    char sub[64];
    if (m.play == PlayMode::FreePractice) std::snprintf(sub, sizeof(sub), "%s  ·  PRACTICE", rulesetDisplayName(m.mode));
    else if (m.bestOf <= 1) std::snprintf(sub, sizeof(sub), "%s  ·  SINGLE FRAME", rulesetDisplayName(m.mode));
    else std::snprintf(sub, sizeof(sub), "%s  ·  BEST OF %d", rulesetDisplayName(m.mode), m.bestOf);
    textCentered(dl, body, 13.5f * s, ImVec2((ca.x + cb.x) * 0.5f, ca.y + (cb.y - ca.y) * 0.80f), kGold, sub);

    // Shot clock bar under the active player
    if (m.shotClockOn) {
        const int ap = m.players[0].active ? 0 : 1;
        const float px = ap == 0 ? x0 : x0 + sideW + centerW;
        const float frac = static_cast<float>(std::clamp(m.clockRemaining / std::max(m.clockLimit, 1.0), 0.0, 1.0));
        const ImU32 col = m.clockRemaining <= 5.0 ? rgba(230, 50, 40) : (m.clockRemaining <= 10.0 ? rgba(240, 170, 40) : rgba(80, 200, 120));
        const float by = y0 + H + 4.0f * s;
        dl->AddRectFilled(ImVec2(px, by), ImVec2(px + sideW, by + 5.0f * s), rgba(255, 255, 255, 25), 2.0f);
        dl->AddRectFilled(ImVec2(px, by), ImVec2(px + sideW * frac, by + 5.0f * s), col, 2.0f);
        char t[16];
        std::snprintf(t, sizeof(t), "%.0f", std::ceil(m.clockRemaining));
        textAt(dl, body, 16.0f * s, ImVec2(ap == 0 ? px + sideW + 6.0f * s : px - 6.0f * s, by + 2.5f * s), col, t, ap == 1);
    }

    // Context line above the board: ball on, break, banner, 9-Ball rail
    std::string info = m.ballOn.empty() ? std::string() : "On: " + m.ballOn;
    if (m.mode == GameRulesetType::Snooker) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%sBreak %d  ·  Remaining %d", info.empty() ? "" : "   ", m.snookerBreak, m.pointsRemaining);
        info += buf;
    }
    const float infoY = y0 - (m.players[0].tray.empty() && m.players[1].tray.empty() ? 16.0f : 40.0f) * s;
    if (!m.tableTray.empty()) {
        const float r = 10.0f * s;
        const float total = static_cast<float>(m.tableTray.size()) * (r * 2.0f + 5.0f * s);
        float x = disp.x * 0.5f - total * 0.5f + r;
        for (const auto& b : m.tableTray) {
            drawTrayBall(dl, ImVec2(x, infoY - 4.0f * s), r, b, body);
            x += r * 2.0f + 5.0f * s;
        }
    } else if (!info.empty()) {
        const ImVec2 sz = body->CalcTextSizeA(16.0f * s, 1e9f, 0.0f, info.c_str());
        const ImVec2 c(disp.x * 0.5f, infoY);
        dl->AddRectFilled(ImVec2(c.x - sz.x * 0.5f - 12.0f * s, c.y - sz.y * 0.5f - 4.0f * s),
                          ImVec2(c.x + sz.x * 0.5f + 12.0f * s, c.y + sz.y * 0.5f + 4.0f * s), rgba(8, 9, 11, 200), 12.0f * s);
        textCentered(dl, body, 16.0f * s, c, rgba(236, 236, 232), info.c_str());
    }
}

void Hud::toastsPanel(const ToastQueue& toasts, float s) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    float y = 74.0f * s;
    for (auto it = toasts.toasts().rbegin(); it != toasts.toasts().rend(); ++it) {
        const auto& t = *it;
        const float a = static_cast<float>(ToastQueue::alpha(t));
        const float slide = static_cast<float>(ToastQueue::slide(t));
        const float size = 19.0f * s;
        const ImVec2 sz = font->CalcTextSizeA(size, 1e9f, 0.0f, t.text.c_str());
        const float w = sz.x + 44.0f * s, h = sz.y + 18.0f * s;
        const float yy = y - (1.0f - slide) * 16.0f * s;
        const ImVec2 p0(disp.x * 0.5f - w * 0.5f, yy), p1(disp.x * 0.5f + w * 0.5f, yy + h);
        ImU32 accent = kGold;
        if (t.kind == ToastKind::Foul) accent = rgba(226, 58, 48);
        else if (t.kind == ToastKind::Warning) accent = rgba(240, 168, 40);
        else if (t.kind == ToastKind::Success) accent = rgba(70, 200, 120);
        dl->AddRectFilled(p0, p1, withAlpha(rgba(10, 11, 13, 235), a), h * 0.5f);
        dl->AddRectFilled(p0, ImVec2(p0.x + 6.0f * s, p1.y), withAlpha(accent, a), h * 0.5f, ImDrawFlags_RoundCornersLeft);
        dl->AddRect(p0, p1, withAlpha(accent, a * 0.55f), h * 0.5f, 0, 1.2f);
        dl->AddText(font, size, ImVec2(p0.x + 24.0f * s, p0.y + 9.0f * s), withAlpha(rgba(245, 245, 240), a), t.text.c_str());
        y += h + 8.0f * s;
    }
}

void Hud::perfPanel(const PerfReadout& p, float s) {
    const app::PerfSummary& ps = p.summary;
    char lines[8][160];
    int n = 0;
    std::snprintf(lines[n++], sizeof(lines[0]), "GPU  %s", p.gpuName.empty() ? "(unknown)" : p.gpuName.c_str());
    std::snprintf(lines[n++], sizeof(lines[0]), "%.0f FPS  ·  %.1f ms avg  ·  worst %.1f ms", ps.fps, ps.avg.frameMs, ps.worstFrameMs);
    std::snprintf(lines[n++], sizeof(lines[0]), "%dx%d  ·  %s  ·  VSync %s", p.width, p.height, p.quality, p.vsync);
    if (ps.hasGpu)
        std::snprintf(lines[n++], sizeof(lines[0]), "GPU scene  %.2f ms", ps.avg.gpuSceneMs);
    else
        std::snprintf(lines[n++], sizeof(lines[0]), "GPU scene  (no timer)");
    std::snprintf(lines[n++], sizeof(lines[0]), "CPU  logic %.2f  ·  scene %.2f  ·  UI %.2f ms", ps.avg.logicMs, ps.avg.sceneCpuMs, ps.avg.uiMs);
    std::snprintf(lines[n++], sizeof(lines[0]), "Present / wait  %.2f ms", ps.avg.presentMs);
    std::snprintf(lines[n++], sizeof(lines[0]), "%s", p.bottleneck);

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* f = ImGui::GetFont();
    const float size = 14.0f * s;
    const float lineH = size * 1.35f;
    float w = 0.0f;
    for (int i = 0; i < n; ++i) w = std::max(w, f->CalcTextSizeA(size, 1e9f, 0.0f, lines[i]).x);
    const ImVec2 p0(16.0f * s, 56.0f * s);
    const ImVec2 p1(p0.x + w + 24.0f * s, p0.y + lineH * static_cast<float>(n) + 14.0f * s);
    dl->AddRectFilled(p0, p1, rgba(8, 9, 11, 215), 10.0f * s);
    dl->AddRect(p0, p1, rgba(212, 175, 90, 140), 10.0f * s, 0, 1.0f);
    for (int i = 0; i < n; ++i) {
        const ImU32 col = i == n - 1 ? rgba(240, 200, 110) : (i == 0 ? rgba(245, 245, 240) : rgba(210, 210, 204));
        dl->AddText(f, size, ImVec2(p0.x + 12.0f * s, p0.y + 7.0f * s + lineH * static_cast<float>(i)), col, lines[i]);
    }
}

HudActions Hud::draw(const HudModel& m, const ToastQueue& toasts, const ImGuiRaylibBackend& gui) {
    HudActions act{};
    const float s = gui.scale();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const ImGuiWindowFlags overlay = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

    scoreboard(m, gui, s);

    // ---- Top-left: context chip ----
    {
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        ImFont* f = ImGui::GetFont();
        char buf[160];
        const char* assist = m.assist == app::AimAssistMode::Full ? "Full aim" : (m.assist == app::AimAssistMode::Short ? "Short aim" : "Pro (no aim line)");
        const char* tail = m.cursorLocked ? "Hold Alt for cursor  ·  H: controls" : "H: controls";
        if (m.showFps)
            std::snprintf(buf, sizeof(buf), "%s  ·  %s  ·  %d FPS  ·  %s", m.cameraName, assist, m.fps, tail);
        else
            std::snprintf(buf, sizeof(buf), "%s  ·  %s  ·  %s", m.cameraName, assist, tail);
        const float size = 15.0f * s;
        const ImVec2 sz = f->CalcTextSizeA(size, 1e9f, 0.0f, buf);
        const ImVec2 p(16.0f * s, 16.0f * s);
        dl->AddRectFilled(p, ImVec2(p.x + sz.x + 24.0f * s, p.y + sz.y + 12.0f * s), rgba(8, 9, 11, 190), 14.0f * s);
        dl->AddText(f, size, ImVec2(p.x + 12.0f * s, p.y + 6.0f * s), rgba(220, 220, 214), buf);
    }
    if (m.perf.show) perfPanel(m.perf, s);

    // ---- Top-right: action buttons ----
    ImGui::SetNextWindowPos(ImVec2(disp.x - 14.0f * s, 12.0f * s), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.0f);
    if (ImGui::Begin("##hud_buttons", nullptr, overlay)) {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 14.0f * s);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.06f, 0.07f, 0.08f, 0.82f));
        auto button = [&](const char* label, bool enabled = true) {
            ImGui::SameLine();
            ImGui::BeginDisabled(!enabled);
            const bool r = ImGui::Button(label);
            ImGui::EndDisabled();
            return r;
        };
        ImGui::NewLine();
        if (m.practice) {
            if (button("Undo", m.canUndo && !m.simulating)) act.undo = true;
            if (button("Retry", m.canRetry && !m.simulating)) act.retry = true;
        }
        if (m.canPushOut && button("Push-Out")) act.pushOut = true;
        if (m.shotClockOn && m.canExtend && button("+30s")) act.extension = true;
        if (button("Replay", m.replayAvailable && !m.simulating && !m.replayPlaying)) act.replay = true;
        if (button("Camera")) act.cycleCamera = true;
        if (button(m.muted ? "Sound Off" : "Sound On")) act.mute = true;
        if (button(m.fullscreen ? "Windowed" : "Fullscreen")) act.fullscreen = true;
        if (button("Menu")) act.pause = true;
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }
    ImGui::End();

    // ---- Right edge: spin dial, elevation and power ----
    {
        const float R = 50.0f * s;
        ImGui::SetNextWindowPos(ImVec2(disp.x - 16.0f * s, disp.y * 0.5f), ImGuiCond_Always, ImVec2(1.0f, 0.5f));
        ImGui::SetNextWindowBgAlpha(0.72f);
        if (ImGui::Begin("##hud_cue", nullptr, overlay)) {
            ImGui::TextDisabled("SPIN");
            double tx = m.tipX, ty = m.tipY;
            if (spinDial("##spin", tx, ty, R, !m.simulating)) {
                act.spinEdited = true;
                act.spinX = tx;
                act.spinY = ty;
            }
            ImGui::Text("Elev %4.1f°", m.elevationDeg);
            if (m.minElevationDeg > 0.5) ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.35f, 1.0f), "min %.1f°", m.minElevationDeg);
            ImGui::Spacing();
            ImGui::TextDisabled(m.pushThrough ? "PUSH" : "POWER");
            // Vertical power meter
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float w = R * 2.0f + 8.0f, h = 16.0f * s;
            dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), rgba(255, 255, 255, 22), 4.0f);
            const float f = static_cast<float>(std::clamp(m.power, 0.0, 1.0));
            const ImU32 col = f > 0.85f ? rgba(230, 70, 50) : (f > 0.55f ? rgba(240, 180, 50) : rgba(90, 205, 120));
            if (f > 0.0f) dl->AddRectFilled(p, ImVec2(p.x + w * f, p.y + h), col, 4.0f);
            for (int k = 1; k < 4; ++k) {
                const float x = p.x + w * static_cast<float>(k) / 4.0f;
                dl->AddLine(ImVec2(x, p.y + 2.0f), ImVec2(x, p.y + h - 2.0f), rgba(0, 0, 0, 90), 1.0f);
            }
            ImGui::Dummy(ImVec2(w, h));
            char pct[16];
            std::snprintf(pct, sizeof(pct), "%3.0f%%", m.power * 100.0);
            ImGui::TextUnformatted(pct);
        }
        ImGui::End();
    }

    // ---- Centre prompts ----
    auto pill = [&](const char* id, const char* text, ImVec4 col, float y) {
        ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, y), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.78f);
        if (ImGui::Begin(id, nullptr, overlay | ImGuiWindowFlags_NoInputs)) ImGui::TextColored(col, "%s", text);
        ImGui::End();
    };
    if (m.aiThinking) {
        ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, 18.0f * s), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.8f);
        if (ImGui::Begin("##ai", nullptr, overlay | ImGuiWindowFlags_NoInputs)) {
            ImGui::TextUnformatted("AI is studying the table...");
            ImGui::ProgressBar(static_cast<float>(m.aiProgress), ImVec2(220.0f * s, 6.0f * s), "");
        }
        ImGui::End();
    } else if (m.placingCueBall) {
        pill("##place", m.placementValid ? "Ball in hand: move the mouse or arrows (Shift: fine), click to place"
                                         : "Ball in hand: that spot is not allowed",
             m.placementValid ? ImVec4(0.75f, 0.95f, 0.8f, 1.0f) : ImVec4(1.0f, 0.55f, 0.5f, 1.0f), 18.0f * s);
    }
    if (m.replayPlaying) {
        ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, 18.0f * s), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.85f);
        if (ImGui::Begin("##replay", nullptr, overlay)) {
            ImGui::TextColored(ImVec4(0.95f, 0.3f, 0.25f, 1.0f), "REPLAY");
            ImGui::SameLine();
            const float frac = m.replayDuration > 0.0 ? static_cast<float>(m.replayT / m.replayDuration) : 0.0f;
            ImGui::ProgressBar(std::clamp(frac, 0.0f, 1.0f), ImVec2(240.0f * s, 8.0f * s), "");
            ImGui::SameLine();
            if (ImGui::RadioButton("0.5x", m.replaySpeed < 0.75)) act.replayHalf = true;
            ImGui::SameLine();
            if (ImGui::RadioButton("1x", m.replaySpeed >= 0.75)) act.replayFull = true;
            ImGui::SameLine();
            if (ImGui::Button("Stop")) act.replayStop = true;
        }
        ImGui::End();
    }
    if (m.strokeArmed) {
        ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, disp.y - 150.0f * s), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##cancel", nullptr, overlay)) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.12f, 0.10f, 0.9f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.70f, 0.16f, 0.12f, 1.0f));
            if (ImGui::Button("Cancel Shot  (RMB / Esc)")) act.cancelShot = true;
            ImGui::PopStyleColor(2);
        }
        ImGui::End();
    }
    if (!m.banner.empty() && !m.simulating && !m.replayPlaying && !m.aiThinking && !m.placingCueBall)
        pill("##banner", m.banner.c_str(), ImVec4(0.92f, 0.86f, 0.7f, 1.0f), 18.0f * s);

    toastsPanel(toasts, s);
    return act;
}

} // namespace snooker::ui
