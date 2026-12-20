#include "app/ui/hud.hpp"

#include "app/ui/hud_layout.hpp"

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

void Hud::playerCards(const HudModel& m, const ImGuiRaylibBackend& gui, float s) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImFont* big = gui.display() ? gui.display() : ImGui::GetFont();
    ImFont* body = gui.body() ? gui.body() : ImGui::GetFont();
    const float x0 = 24.0f * s;
    const float W = 300.0f * s;
    float y = 20.0f * s;

    // Match line: mode, length and what is on
    const std::string header = matchHeader(m.mode, m.play, m.bestOf, m.ballOn);
    const float hs = 13.5f * s;
    dl->AddRectFilled(ImVec2(x0 - 6.0f * s, y - 4.0f * s),
                      ImVec2(x0 + body->CalcTextSizeA(hs, 1e9f, 0.0f, header.c_str()).x + 10.0f * s, y + hs + 4.0f * s),
                      rgba(8, 9, 11, 150), 6.0f * s);
    dl->AddText(body, hs, ImVec2(x0 + 2.0f * s, y), kGold, header.c_str());
    y += hs + 10.0f * s;
    if (m.mode == GameRulesetType::Snooker) {
        const std::string line = snookerLine(m.snookerBreak, m.pointsRemaining);
        const float ls = 14.5f * s;
        dl->AddRectFilled(ImVec2(x0 - 6.0f * s, y - 4.0f * s),
                          ImVec2(x0 + body->CalcTextSizeA(ls, 1e9f, 0.0f, line.c_str()).x + 10.0f * s, y + ls + 4.0f * s),
                          rgba(8, 9, 11, 150), 6.0f * s);
        dl->AddText(body, ls, ImVec2(x0 + 2.0f * s, y), rgba(232, 228, 218), line.c_str());
        y += ls + 10.0f * s;
    }

    if (!m.calledPocket.empty()) {
        const std::string line = calledPocketLine(m.calledPocket, m.callChangeable);
        const float ls = 14.5f * s;
        const float tw = body->CalcTextSizeA(ls, 1e9f, 0.0f, line.c_str()).x;
        dl->AddRectFilled(ImVec2(x0 - 6.0f * s, y - 4.0f * s), ImVec2(x0 + tw + 26.0f * s, y + ls + 4.0f * s),
                          rgba(38, 31, 18, 230), 6.0f * s);
        dl->AddRect(ImVec2(x0 - 6.0f * s, y - 4.0f * s), ImVec2(x0 + tw + 26.0f * s, y + ls + 4.0f * s), kGold,
                    6.0f * s, 0, 1.2f * s);
        dl->AddCircleFilled(ImVec2(x0 + 5.0f * s, y + ls * 0.5f), 5.0f * s, rgba(18, 18, 20), 16);
        dl->AddCircle(ImVec2(x0 + 5.0f * s, y + ls * 0.5f), 5.0f * s, kGold, 16, 1.2f * s);
        dl->AddText(body, ls, ImVec2(x0 + 16.0f * s, y), rgba(255, 228, 160), line.c_str());
        y += ls + 10.0f * s;
    }

    for (int i = 0; i < 2; ++i) {
        const auto& p = m.players[static_cast<std::size_t>(i)];
        if (p.name.empty()) continue; // Practice: one card
        const bool tray = !p.tray.empty();
        const float H = (tray ? 80.0f : 56.0f) * s;
        const ImVec2 a(x0, y), b(x0 + W, y + H);
        dl->AddRectFilled(a, b, p.active ? rgba(38, 31, 18, 236) : kPanel, 10.0f * s);
        dl->AddRect(a, b, p.active ? kGold : rgba(255, 255, 255, 28), 10.0f * s, 0, p.active ? 1.5f * s : 1.0f);
        const float rowY = a.y + 28.0f * s;
        float nameX = a.x + 16.0f * s;
        if (p.active) {
            dl->AddCircleFilled(ImVec2(nameX + 4.5f * s, rowY - (p.tag.empty() ? 0.0f : 7.0f * s)), 4.5f * s, kGold, 12);
            nameX += 18.0f * s;
        }
        const ImU32 nameCol = p.active ? rgba(255, 255, 255) : kTextDim;
        if (p.tag.empty()) {
            textAt(dl, body, 19.0f * s, ImVec2(nameX, rowY), nameCol, p.name.c_str());
        } else {
            textAt(dl, body, 19.0f * s, ImVec2(nameX, rowY - 7.0f * s), nameCol, p.name.c_str());
            textAt(dl, body, 12.0f * s, ImVec2(nameX, rowY + 12.0f * s), p.active ? kGold : rgba(170, 160, 136),
                   p.tag.c_str());
        }
        // Score on the right, frame pips just left of it
        char score[16];
        std::snprintf(score, sizeof(score), "%d", p.score);
        const float scoreSize = 28.0f * s;
        const float scoreW = big->CalcTextSizeA(scoreSize, 1e9f, 0.0f, score).x;
        textAt(dl, big, scoreSize, ImVec2(b.x - 16.0f * s, rowY), p.active ? rgba(255, 228, 160) : rgba(220, 220, 214),
               score, true);
        const FramePips pips = framePips(m.play, m.bestOf, p.frames);
        float px = b.x - 16.0f * s - scoreW - 16.0f * s;
        for (int k = pips.total - 1; k >= 0; --k) {
            const ImVec2 c(px, rowY);
            if (k < pips.filled) dl->AddCircleFilled(c, 4.5f * s, kGold, 12);
            else dl->AddCircle(c, 4.5f * s, kGoldDim, 12, 1.4f * s);
            px -= 13.0f * s;
        }
        // Group tray (Heyball, once the table is decided)
        if (tray) {
            const float r = 8.5f * s;
            float bx = a.x + 16.0f * s + r;
            for (const auto& tb : p.tray) {
                drawTrayBall(dl, ImVec2(bx, a.y + 62.0f * s), r, tb, body);
                bx += r * 2.0f + 4.0f * s;
            }
        }
        // Shot clock along the active card's bottom edge
        if (m.shotClockOn && p.active) {
            const float frac = static_cast<float>(std::clamp(m.clockRemaining / std::max(m.clockLimit, 1.0), 0.0, 1.0));
            const ImU32 col = m.clockRemaining <= 5.0 ? rgba(230, 50, 40)
                                                       : (m.clockRemaining <= 10.0 ? rgba(240, 170, 40) : rgba(80, 200, 120));
            const float by0 = b.y - 6.0f * s, by1 = b.y - 3.0f * s;
            const float bx0 = a.x + 12.0f * s, bx1 = b.x - 12.0f * s;
            dl->AddRectFilled(ImVec2(bx0, by0), ImVec2(bx1, by1), rgba(255, 255, 255, 25), 2.0f * s);
            dl->AddRectFilled(ImVec2(bx0, by0), ImVec2(bx0 + (bx1 - bx0) * frac, by1), col, 2.0f * s);
            char t[16];
            std::snprintf(t, sizeof(t), "%.0f", std::ceil(m.clockRemaining));
            textAt(dl, body, 17.0f * s, ImVec2(b.x + 10.0f * s, (a.y + b.y) * 0.5f), col, t);
        }
        y = b.y + 8.0f * s;
    }

    // 9-Ball: the balls left, in order, the lowest ringed
    if (!m.tableTray.empty()) {
        const float r = 10.0f * s;
        float bx = x0 + r + 2.0f * s;
        for (const auto& tb : m.tableTray) {
            drawTrayBall(dl, ImVec2(bx, y + r + 2.0f * s), r, tb, body);
            bx += r * 2.0f + 5.0f * s;
        }
    }
}

void Hud::cueGauge(const HudModel& m, HudActions& act, const ImGuiRaylibBackend& gui, float s) {
    ImFont* body = gui.body() ? gui.body() : ImGui::GetFont();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float D = 188.0f * s;       // Dark disc
    const float ringR = 82.0f * s;    // Power ring
    const float ringW = 8.0f * s;
    const float R = 54.0f * s;        // Cue ball (spin)
    const float labelH = 34.0f * s;
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar;
    ImGui::SetNextWindowPos(ImVec2(disp.x - 28.0f * s, disp.y - 20.0f * s), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowSize(ImVec2(D, D + labelH), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    if (ImGui::Begin("##hud_cue", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = ImGui::GetWindowPos();
        const ImVec2 c(wp.x + D * 0.5f, wp.y + D * 0.5f);
        dl->AddCircleFilled(c, D * 0.5f, rgba(12, 13, 15, 218), 96);
        dl->AddCircle(c, D * 0.5f, rgba(255, 255, 255, 28), 96, 1.0f);
        dl->AddCircle(c, ringR, rgba(255, 255, 255, 30), 96, ringW);
        const float f = static_cast<float>(std::clamp(m.power, 0.0, 1.0));
        if (f > 0.002f) {
            const int band = powerBand(m.power);
            const ImU32 col = band == 2 ? rgba(232, 72, 52) : (band == 1 ? rgba(242, 170, 60) : kGold);
            constexpr float kTop = -1.5707963f;
            dl->PathArcTo(c, ringR, kTop, kTop + 6.2831853f * f, 96);
            dl->PathStroke(col, 0, ringW);
        }
        ImGui::SetCursorScreenPos(ImVec2(c.x - R - 4.0f, c.y - R - 4.0f));
        double tx = m.tipX, ty = m.tipY;
        if (spinDial("##spin", tx, ty, R, !m.simulating)) {
            act.spinEdited = true;
            act.spinX = tx;
            act.spinY = ty;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Spin: drag the tip; double-click to centre (W A S D)");
        // Read-out under the gauge
        char line[96];
        const char* what = m.pushThrough ? "Push" : "Power";
        if (m.minElevationDeg > 0.5)
            std::snprintf(line, sizeof(line), "%s %.0f%%  ·  Elev %.1f°  ·  min %.1f°", what, m.power * 100.0, m.elevationDeg,
                          m.minElevationDeg);
        else
            std::snprintf(line, sizeof(line), "%s %.0f%%  ·  Elev %.1f°", what, m.power * 100.0, m.elevationDeg);
        const float ts = 14.0f * s;
        const ImVec2 sz = body->CalcTextSizeA(ts, 1e9f, 0.0f, line);
        const ImVec2 lc(c.x + std::min(0.0f, D * 0.5f - sz.x * 0.5f - 12.0f * s), wp.y + D + labelH * 0.5f + 2.0f * s);
        dl->AddRectFilled(ImVec2(lc.x - sz.x * 0.5f - 12.0f * s, lc.y - sz.y * 0.5f - 4.0f * s),
                          ImVec2(lc.x + sz.x * 0.5f + 12.0f * s, lc.y + sz.y * 0.5f + 4.0f * s), rgba(12, 13, 15, 200),
                          99.0f);
        textCentered(dl, body, ts, lc, rgba(232, 228, 218), line);
    }
    ImGui::End();
    ImGui::PopStyleVar();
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
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const ImVec2 p0(disp.x - 24.0f * s - w - 24.0f * s, 80.0f * s); // Under the menu button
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

    playerCards(m, gui, s);
    if (m.perf.show) perfPanel(m.perf, s);

    // ---- Top right: the menu button, plus buttons that only exist right now ----
    ImGui::SetNextWindowPos(ImVec2(disp.x - 24.0f * s, 20.0f * s), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    if (ImGui::Begin("##hud_buttons", nullptr, overlay)) {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f * s);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.05f, 0.055f, 0.06f, 0.82f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.12f));
        const float bh = 48.0f * s;
        bool first = true;
        auto next = [&]() {
            if (!first) ImGui::SameLine(0.0f, 8.0f * s);
            first = false;
        };
        auto button = [&](const char* label, bool enabled = true) {
            next();
            ImGui::BeginDisabled(!enabled);
            const bool r = ImGui::Button(label, ImVec2(0.0f, bh));
            ImGui::EndDisabled();
            return r;
        };
        if (m.showFps) {
            next();
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (bh - ImGui::GetTextLineHeight()) * 0.5f);
            ImGui::TextColored(ImVec4(0.85f, 0.83f, 0.78f, 0.9f), "%d FPS", m.fps);
            ImGui::SetCursorPosY(0.0f);
        }
        if (m.practice) {
            if (button("Undo (U)", m.canUndo && !m.simulating)) act.undo = true;
            if (button("Retry (T)", m.canRetry && !m.simulating)) act.retry = true;
        }
        if (m.canPushOut && button("Push-Out (P)")) act.pushOut = true;
        if (m.shotClockOn && m.canExtend && button("+30 s (E)")) act.extension = true;
        next();
        if (ImGui::Button("##menu", ImVec2(bh, bh))) act.pause = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Menu (Esc)");
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            const float cx = (a.x + b.x) * 0.5f, cy = (a.y + b.y) * 0.5f, hw = 9.0f * s;
            for (int k = -1; k <= 1; ++k)
                dl->AddLine(ImVec2(cx - hw, cy + k * 6.0f * s), ImVec2(cx + hw, cy + k * 6.0f * s), rgba(242, 238, 230),
                            1.8f * s);
        }
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
    }
    ImGui::End();
    ImGui::PopStyleVar();

    // ---- Bottom right: spin and power in one gauge ----
    cueGauge(m, act, gui, s);

    // ---- Bottom left: the control hint, for the first few shots ----
    if (m.hintAlpha > 0.0f && !m.hint.empty()) {
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        ImFont* f = gui.body() ? gui.body() : ImGui::GetFont();
        const float size = 14.0f * s;
        const ImVec2 sz = f->CalcTextSizeA(size, 1e9f, 0.0f, m.hint.c_str());
        const ImVec2 p0(24.0f * s, disp.y - 28.0f * s - sz.y - 16.0f * s);
        const ImVec2 p1(p0.x + sz.x + 28.0f * s, disp.y - 28.0f * s);
        dl->AddRectFilled(p0, p1, withAlpha(rgba(12, 13, 15, 170), m.hintAlpha), 99.0f);
        dl->AddText(f, size, ImVec2(p0.x + 14.0f * s, p0.y + 8.0f * s), withAlpha(rgba(226, 222, 212), m.hintAlpha),
                    m.hint.c_str());
    }

    // ---- Top centre prompts ----
    auto pill = [&](const char* id, const char* text, ImVec4 col, float y, float alpha) {
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
        ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, y), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.80f);
        if (ImGui::Begin(id, nullptr, overlay | ImGuiWindowFlags_NoInputs)) ImGui::TextColored(col, "%s", text);
        ImGui::End();
        ImGui::PopStyleVar();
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
             m.placementValid ? ImVec4(0.75f, 0.95f, 0.8f, 1.0f) : ImVec4(1.0f, 0.55f, 0.5f, 1.0f), 18.0f * s, 1.0f);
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
        ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, disp.y - 28.0f * s), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
        ImGui::SetNextWindowBgAlpha(0.0f);
        if (ImGui::Begin("##cancel", nullptr, overlay)) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.12f, 0.10f, 0.9f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.70f, 0.16f, 0.12f, 1.0f));
            if (ImGui::Button("Cancel Shot  (RMB / Esc)")) act.cancelShot = true;
            ImGui::PopStyleColor(2);
        }
        ImGui::End();
    }
    if (!m.banner.empty() && m.bannerAlpha > 0.0f && !m.simulating && !m.replayPlaying && !m.aiThinking && !m.placingCueBall)
        pill("##banner", m.banner.c_str(), ImVec4(0.96f, 0.84f, 0.56f, 1.0f), 18.0f * s, m.bannerAlpha);

    toastsPanel(toasts, s);
    return act;
}

} // namespace snooker::ui
