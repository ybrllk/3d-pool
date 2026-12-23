#include "app/ui/hud.hpp"

#include "app/text/strings.hpp"
#include "app/ui/hud_layout.hpp"
#include "app/ui/theme.hpp"
#include "core/miscue.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace snooker::ui {

using namespace theme;

using text::tr;
using text::trf;

namespace {

std::string fixed(double v, int decimals) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.*f", decimals, v);
    return b;
}

// Remaining balls on a white capsule, so every ball colour shows on every pill. Returns its width.
float trayWidth(std::size_t n, float d, float s) { return static_cast<float>(n) * (d + 4.0f * s) - 4.0f * s + 20.0f * s; }

void drawTray(ImDrawList* dl, ImFont* font, const std::vector<TrayBall>& tray, ImVec2 leftMid, float d, float s) {
    const float w = trayWidth(tray.size(), d, s), h = d + 12.0f * s;
    dl->AddRectFilled(ImVec2(leftMid.x, leftMid.y - h * 0.5f), ImVec2(leftMid.x + w, leftMid.y + h * 0.5f), kWhite, h * 0.5f);
    float x = leftMid.x + 10.0f * s + d * 0.5f;
    for (const auto& b : tray) {
        if (b.highlight) dl->AddCircleFilled(ImVec2(x, leftMid.y), d * 0.5f + 4.0f * s, kAmber);
        theme::ball(dl, font, ImVec2(x, leftMid.y), d * 0.5f, b.number, snookerBallColor(b.color));
        x += d + 4.0f * s;
    }
}

// The cue ball seen from the cue: the circle the tip holds in, and the tip
void tipBall(ImDrawList* dl, ImVec2 c, float R, double tipX, double tipY, double safe, float alpha = 1.0f) {
    const ImU32 cols[] = {kGreen, kAmber, kRed};
    const ImU32 col = withAlpha(cols[static_cast<int>(tipRisk(tipX, tipY, safe))], alpha);
    const ImU32 line = withAlpha(rgb(195, 199, 211), alpha);
    const float reach = R * static_cast<float>(kMaxTipOffset), hold = R * static_cast<float>(safe);
    dl->AddCircleFilled(c, R, withAlpha(kWhite, alpha));
    dl->AddCircleFilled(c, hold, withAlpha(rgb(217, 239, 223), alpha));
    dl->AddLine(ImVec2(c.x - reach, c.y), ImVec2(c.x + reach, c.y), line, R * 0.025f);
    dl->AddLine(ImVec2(c.x, c.y - reach), ImVec2(c.x, c.y + reach), line, R * 0.025f);
    dl->AddCircle(c, hold, col, 0, R * 0.05f);
    dl->AddCircleFilled(ImVec2(c.x + static_cast<float>(tipX) * R, c.y - static_cast<float>(tipY) * R), R * 0.115f, col);
}

} // namespace

bool Hud::spinDial(const char* id, double& tipX, double& tipY, double safe, float R, bool interactive) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 c(p0.x + R, p0.y + R);
    ImGui::InvisibleButton(id, ImVec2(R * 2.0f, R * 2.0f));
    bool edited = false;
    if (interactive && ImGui::IsItemActive()) {
        const ImVec2 m = ImGui::GetIO().MousePos;
        double x = (m.x - c.x) / R, y = -(m.y - c.y) / R;
        tipX = x; // The stroke keeps it in reach
        tipY = y;
        edited = true;
    }
    if (interactive && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
        tipX = tipY = 0.0;
        edited = true;
    }
    const double r = std::hypot(tipX, tipY), k = r > kMaxTipOffset ? kMaxTipOffset / r : 1.0;
    tipBall(dl, c, R, tipX * k, tipY * k, safe);
    return edited;
}

float Hud::scoreBar(const HudModel& m, const ImGuiRaylibBackend& gui, float s, bool hideFacts) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const bool snooker = m.mode == GameRulesetType::Snooker;
    const bool nine = isNineBall(m.mode);
    const int players = m.players[1].name.empty() ? 1 : 2;
    const ScoreBarLayout L = scoreBarLayout(disp.x, s, players, m.shotClockOn || snooker || nine);

    for (int i = 0; i < players; ++i) {
        const PlayerPanel& p = m.players[static_cast<std::size_t>(i)];
        const UiRect& r = L.pill[i];
        const bool mirror = i == 1;
        const float cy = r.y + r.h * 0.5f, round = r.h * 0.5f;
        if (p.active) { // White edge around the player at the table
            const float e = 6.0f * s;
            dl->AddRectFilled(ImVec2(r.x - e, r.y - e), ImVec2(r.right() + e, r.bottom() + e), kWhite, round + e);
        }
        dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), p.active ? kBlue : kSlate, round);

        // Score on the outer end
        const float R = 40.0f * s;
        const ImVec2 sc(mirror ? r.right() - round : r.x + round, cy);
        dl->AddCircleFilled(sc, R, kWhite);
        char score[16];
        std::snprintf(score, sizeof(score), "%d", pillScore(m.mode, m.play, p.score, p.frames));
        ImFont* df = gui.display(64.0f * s);
        theme::text(dl, df, fitSize(df, 64.0f * s, R * 1.6f, score), sc, 0.5f, kInk, score);

        // This player's balls on the inner end
        float inner = 24.0f * s;
        if (!p.tray.empty()) {
            const float d = trayBallDiameter(static_cast<int>(p.tray.size()), s);
            const float w = trayWidth(p.tray.size(), d, s);
            drawTray(dl, gui.bold(), p.tray, ImVec2(mirror ? r.x + 22.0f * s : r.right() - 22.0f * s - w, cy), d, s);
            inner += w + 14.0f * s;
        }

        // Name, with frame pips (snooker) or a short tag under it. A tray already says the group.
        const float edge = mirror ? sc.x - R - 18.0f * s : sc.x + R + 18.0f * s;
        const float room = mirror ? edge - (r.x + inner) : (r.right() - inner) - edge;
        const float align = mirror ? 1.0f : 0.0f;
        const FramePips pips = snooker ? framePips(m.play, m.bestOf, p.frames) : FramePips{};
        const bool tag = p.tray.empty() && !p.tag.empty();
        const bool second = tag || pips.total > 0;
        const float ny = second ? cy - 13.0f * s : cy;
        const float ns = fitSize(gui.bold(), 38.0f * s, room, p.name.c_str());
        theme::text(dl, gui.bold(), ns, ImVec2(edge, ny), align, kWhite, p.name.c_str());
        const float y2 = cy + 21.0f * s;
        if (pips.total > 0) {
            for (int k = 0; k < pips.total; ++k) {
                const float x = 7.0f * s + static_cast<float>(k) * 20.0f * s;
                const ImVec2 c(mirror ? edge - x : edge + x, y2);
                if (k < pips.filled) dl->AddCircleFilled(c, 7.0f * s, kAmber);
                else dl->AddCircle(c, 6.0f * s, withAlpha(kWhite, 0.55f), 0, 2.0f * s);
            }
        } else if (tag) {
            theme::text(dl, gui.body(), fitSize(gui.body(), 22.0f * s, room, p.tag.c_str()), ImVec2(edge, y2), align,
                        withAlpha(kWhite, 0.85f), p.tag.c_str());
        }
    }

    // Between them: the shot clock, or the ball on
    if (L.discR > 0.0f) {
        const ImVec2 c(L.discX, L.pill[0].y + L.pill[0].h * 0.5f);
        const float R = L.discR, in = R - 14.0f * s;
        if (m.shotClockOn) {
            const float f = static_cast<float>(std::clamp(m.clockRemaining / std::max(m.clockLimit, 1.0), 0.0, 1.0));
            const bool late = m.clockRemaining <= 10.0;
            dl->AddCircleFilled(c, R, kWhite);
            if (f > 0.002f) {
                constexpr float kTop = -1.5707963f;
                dl->PathArcTo(c, R - 7.0f * s, kTop, kTop + 6.2831853f * f);
                dl->PathStroke(late ? kRed : kAmber, 0, 14.0f * s);
            }
            dl->AddCircleFilled(c, in, late ? kRed : kInk);
            char t[16];
            std::snprintf(t, sizeof(t), "%.0f", std::ceil(m.clockRemaining));
            theme::text(dl, gui.display(62.0f * s), 62.0f * s, c, 0.5f, kWhite, t);
        } else {
            dl->AddCircleFilled(c, R, kWhite);
            dl->AddCircleFilled(c, in + 4.0f * s, kSlate); // Between racks nothing is on
            const BallOn on = snooker ? m.ballOn : BallOn{};
            const float br = in + 4.0f * s;
            int lowest = 0;
            for (const auto& b : m.tableTray)
                if (b.highlight) lowest = b.number;
            if (lowest > 0) theme::ball(dl, gui.bold(), c, br, lowest, kInk);
            else if (on.kind == BallOnKind::Colour) theme::ball(dl, gui.bold(), c, br, 0, snookerBallColor(static_cast<BallColor>(on.value)));
            else if (on.kind == BallOnKind::AnyColour) colourWheel(dl, c, br);
            else if (on.kind == BallOnKind::FreeBall) theme::text(dl, gui.bold(), 34.0f * s, c, 0.5f, kWhite, tr("hud|Free"));
        }
    }

    // One line of facts under the bar
    if (hideFacts) return promptTop(L, s, true);
    const float size = ScoreBarLayout::kInfoText * s, gap = 8.0f * s, h = ScoreBarLayout::kInfoHeight * s;
    struct Fact {
        std::string text;
        ImU32 bg, fg;
    };
    std::vector<Fact> facts;
    facts.push_back({matchHeader(m.mode, m.play, m.bestOf, m.ballOn, m.target), withAlpha(kInk, 0.88f), kWhite});
    if (snooker) facts.push_back({snookerLine(m.snookerBreak, m.pointsRemaining), withAlpha(kInk, 0.88f), kWhite});
    if (!m.calledPocket.empty()) facts.push_back({calledPocketLine(m.calledPocket, m.callChangeable, gui.pad()), kAmber, kInk});
    const float td = 26.0f * s;
    const float trayW = m.tableTray.empty() ? 0.0f : trayWidth(m.tableTray.size(), td, s) + gap;
    float total = trayW - gap;
    for (const auto& f : facts) total += chipWidth(gui.body(), size, f.text.c_str()) + gap;
    float x = (disp.x - total) * 0.5f;
    const float y = L.bottom + h * 0.5f;
    for (const auto& f : facts) x += chip(dl, gui.body(), size, ImVec2(x, y), 0.0f, f.bg, f.fg, f.text.c_str()) + gap;
    if (!m.tableTray.empty()) drawTray(dl, gui.bold(), m.tableTray, ImVec2(x, y), td, s); // 9-Ball: what is left, in order
    return promptTop(L, s, false);
}

void Hud::cueGauge(const HudModel& m, HudActions& act, const ImGuiRaylibBackend& gui, float s) {
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float D = kGaugeSize * s, ringW = 32.0f * s;
    const float R = D * 0.5f - ringW; // Cue ball (spin)
    const float left = 150.0f * s;    // Room for the read-outs beside the ring
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar;
    ImGui::SetNextWindowPos(ImVec2(disp.x - kGaugeEdge * s, disp.y - kGaugeEdge * s), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowSize(ImVec2(D, D), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    if (ImGui::Begin("##hud_cue", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = ImGui::GetWindowPos();
        const ImVec2 c(wp.x + D * 0.5f, wp.y + D * 0.5f);
        dl->AddCircleFilled(c, D * 0.5f, kInk);
        const float f = static_cast<float>(std::clamp(m.power, 0.0, 1.0));
        if (f > 0.002f) {
            const ImU32 bands[] = {kAmber, kOrange, kRed};
            constexpr float kTop = -1.5707963f;
            dl->PathArcTo(c, D * 0.5f - ringW * 0.5f, kTop, kTop + 6.2831853f * f);
            dl->PathStroke(bands[powerBand(m.power)], 0, ringW);
        }
        ImGui::SetCursorScreenPos(ImVec2(c.x - R, c.y - R));
        double tx = m.tipX, ty = m.tipY;
        if (spinDial("##spin", tx, ty, m.safeTip, R, !m.simulating)) {
            act.spinEdited = true;
            act.spinX = tx;
            act.spinY = ty;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::PushStyleColor(ImGuiCol_Text, kWhite);
            ImGui::SetTooltip("%s", tr("Spin: drag the tip; double-click to centre (W A S D)"));
            ImGui::PopStyleColor();
        }

        // Read-outs over the ring's lower left: power, and the cue's angle above it
        dl->PushClipRect(ImVec2(wp.x - left - 200.0f * s, wp.y - 60.0f * s), ImVec2(wp.x + D + kGaugeEdge * s, wp.y + D), false);
        char line[64];
        std::snprintf(line, sizeof(line), "%.0f%%", m.power * 100.0);
        const ImVec2 pr(wp.x + 56.0f * s, wp.y + D - 30.0f * s);
        const float pw = 116.0f * s, ph = 60.0f * s;
        dl->AddRectFilled(ImVec2(pr.x - pw, pr.y - ph * 0.5f), ImVec2(pr.x, pr.y + ph * 0.5f), kInk, ph * 0.5f);
        theme::text(dl, gui.display(44.0f * s), 44.0f * s, ImVec2(pr.x - pw * 0.5f, pr.y), 0.5f, kWhite, line);
        const std::string raised = cueRaisedText(m.canShoot, m.elevationDeg, m.minElevationDeg);
        if (m.canShoot && tipRisk(m.tipX, m.tipY, m.safeTip) == TipRisk::Slips)
            chip(dl, gui.body(), 19.0f * s, ImVec2(c.x, wp.y - 24.0f * s), 0.5f, kRed, kWhite, tr("The tip will slip"));
        if (!raised.empty())
            chip(dl, gui.body(), 19.0f * s, ImVec2(wp.x - pw + 44.0f * s, pr.y), 1.0f, withAlpha(kInk, 0.88f), kWhite, raised.c_str());
        dl->PopClipRect();
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void Hud::toastsPanel(const ToastQueue& toasts, const ImGuiRaylibBackend& gui, float top, float s) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    float y = top;
    for (auto it = toasts.toasts().rbegin(); it != toasts.toasts().rend(); ++it) {
        const auto& t = *it;
        const float a = static_cast<float>(ToastQueue::alpha(t));
        const float slide = static_cast<float>(ToastQueue::slide(t));
        ImU32 bg = kWhite, fg = kInk;
        if (t.kind == ToastKind::Foul) bg = kRed, fg = kWhite;
        else if (t.kind == ToastKind::Warning) bg = kAmber;
        else if (t.kind == ToastKind::Success) bg = kGreen, fg = kWhite;
        const float size = 24.0f * s, h = size * 1.9f;
        chip(dl, gui.body(), size, ImVec2(disp.x * 0.5f, y + h * 0.5f - (1.0f - slide) * 16.0f * s), 0.5f, withAlpha(bg, a),
             withAlpha(fg, a), t.text.c_str());
        y += h + 8.0f * s;
    }
}

void Hud::miscuePanel(const MiscueNote& note, const ImGuiRaylibBackend& gui, float top, float s) {
    const float a = note.alpha();
    if (a <= 0.0f) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const std::string why = miscueReason(note.tipX(), note.tipY());
    const char* title = tr("Miscue");
    const float big = 38.0f * s, small = 22.0f * s, R = 50.0f * s, pad = 18.0f * s, h = R * 2.0f + pad * 2.0f;
    const float textW = std::max(gui.display(big)->CalcTextSizeA(big, 1e9f, 0.0f, title).x,
                                 gui.body()->CalcTextSizeA(small, 1e9f, 0.0f, why.c_str()).x);
    const float w = pad + R * 2.0f + pad * 1.3f + textW + pad * 1.6f;
    const float x = kGaugeEdge * s; // At the side: the balls are still rolling
    dl->AddRectFilled(ImVec2(x, top), ImVec2(x + w, top + h), withAlpha(kInk, a), h * 0.5f);
    tipBall(dl, ImVec2(x + pad + R, top + h * 0.5f), R, note.tipX(), note.tipY(), note.safe(), a);
    const float tx = x + pad + R * 2.0f + pad * 1.3f;
    theme::text(dl, gui.display(big), big, ImVec2(tx, top + h * 0.36f), 0.0f, withAlpha(rgb(255, 110, 102), a), title);
    theme::text(dl, gui.body(), small, ImVec2(tx, top + h * 0.70f), 0.0f, withAlpha(kWhite, a), why.c_str());
}

void Hud::perfPanel(const PerfReadout& p, float s) {
    const app::PerfSummary& ps = p.summary;
    const std::string lines[] = {
        trf("GPU  {0}", {p.gpuName.empty() ? tr("(unknown)") : p.gpuName}),
        trf("{0} FPS  ·  {1} ms avg  ·  worst {2} ms", {fixed(ps.fps, 0), fixed(ps.avg.frameMs, 1), fixed(ps.worstFrameMs, 1)}),
        std::to_string(p.width) + "x" + std::to_string(p.height) + "  ·  " + p.quality + "  ·  " + trf("VSync {0}", {p.vsync}),
        ps.hasGpu ? trf("GPU scene  {0} ms", {fixed(ps.avg.gpuSceneMs, 2)}) : tr("GPU scene  (no timer)"),
        trf("CPU  logic {0}  ·  scene {1}  ·  UI {2} ms", {fixed(ps.avg.logicMs, 2), fixed(ps.avg.sceneCpuMs, 2), fixed(ps.avg.uiMs, 2)}),
        trf("Present / wait  {0} ms", {fixed(ps.avg.presentMs, 2)}),
        p.bottleneck};
    const int n = static_cast<int>(std::size(lines));

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* f = ImGui::GetFont();
    const float size = 14.0f * s;
    const float lineH = size * 1.35f;
    float w = 0.0f;
    for (int i = 0; i < n; ++i) w = std::max(w, f->CalcTextSizeA(size, 1e9f, 0.0f, lines[i].c_str()).x);
    const float top = 128.0f * s; // Under the menu button
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const ImVec2 p0(disp.x - 36.0f * s - w - 24.0f * s, top);
    const ImVec2 p1(p0.x + w + 24.0f * s, p0.y + lineH * static_cast<float>(n) + 14.0f * s);
    dl->AddRectFilled(p0, p1, withAlpha(kInk, 0.92f), 18.0f * s);
    for (int i = 0; i < n; ++i) {
        const ImU32 col = i == n - 1 ? kAmber : (i == 0 ? kWhite : rgb(208, 211, 222));
        dl->AddText(f, size, ImVec2(p0.x + 12.0f * s, p0.y + 7.0f * s + lineH * static_cast<float>(i)), col, lines[i].c_str());
    }
}

HudActions Hud::draw(const HudModel& m, const ToastQueue& toasts, const ImGuiRaylibBackend& gui) {
    HudActions act{};
    const float s = gui.scale();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const ImGuiWindowFlags overlay = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

    // The key in a label, or the controller's button for the same thing
    const bool onPad = gui.pad().has_value();
    const auto label = [&](const char* text, std::optional<PadSymbol> sym = {}) {
        return keyLabel(text, onPad, onPad && sym ? padText(*sym, *gui.pad()) : std::string{});
    };

    const bool banner = !m.banner.empty() && m.bannerAlpha > 0.0f && !m.simulating;
    const bool prompting = m.replayPlaying || m.aiThinking || m.placingCueBall || banner;
    float top = scoreBar(m, gui, s, m.overhead && prompting);
    if (m.perf.show) perfPanel(m.perf, s);

    // ---- Top right: the menu button, and under it buttons that only exist right now ----
    ImGui::SetNextWindowPos(ImVec2(disp.x - 36.0f * s, 48.0f * s), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 32.0f * s);
    if (ImGui::Begin("##hud_buttons", nullptr, overlay | ImGuiWindowFlags_NoBackground)) {
        const float bh = 64.0f * s, wide = 168.0f * s;
        const bool extra = m.practice || m.canPushOut || (m.shotClockOn && m.canExtend);
        const float w = extra ? wide : bh;
        ImGui::SetCursorPosX(w - bh);
        if (theme::button("##menu", ImVec2(bh, bh), kWhite, kPaperHover, kInk)) act.pause = true;
        const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        if (ImGui::IsItemHovered()) {
            ImGui::PushStyleColor(ImGuiCol_Text, kWhite);
            ImGui::SetTooltip("%s", tr("Menu (Esc)"));
            ImGui::PopStyleColor();
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float cx = (lo.x + hi.x) * 0.5f, cy = (lo.y + hi.y) * 0.5f, hw = 11.0f * s;
        for (int k = -1; k <= 1; ++k)
            dl->AddRectFilled(ImVec2(cx - hw, cy + static_cast<float>(k) * 8.0f * s - 1.5f * s),
                              ImVec2(cx + hw, cy + static_cast<float>(k) * 8.0f * s + 1.5f * s), kInk, 1.5f * s);
        ImGui::Dummy(ImVec2(0.0f, 4.0f * s));
        const auto extraButton = [&](const std::string& text, bool enabled, ImU32 bg, ImU32 hover) {
            ImGui::BeginDisabled(!enabled);
            const bool r = theme::button(text.c_str(), ImVec2(w, 46.0f * s), bg, hover, kInk);
            ImGui::EndDisabled();
            return r;
        };
        const bool undoOnX = !m.canPushOut && !m.callChangeable; // X has more urgent jobs then
        if (m.practice) {
            if (extraButton(label(tr("Undo  (U)"), undoOnX ? std::optional(PadSymbol::X) : std::nullopt), m.canUndo && !m.simulating, kWhite, kPaperHover)) act.undo = true;
            if (extraButton(label(tr("Retry  (T)"), PadSymbol::View), m.canRetry && !m.simulating, kWhite, kPaperHover)) act.retry = true;
        }
        if (m.canPushOut && extraButton(label(tr("Push-out  (P)"), PadSymbol::X), true, kAmber, rgb(255, 188, 74))) act.pushOut = true;
        if (m.shotClockOn && m.canExtend && extraButton(label(tr("+30 s  (E)"), PadSymbol::View), true, kAmber, rgb(255, 188, 74))) act.extension = true;
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    if (m.showFps && !m.perf.show) {
        const std::string t = trf("{0} FPS", {std::to_string(m.fps)});
        chip(ImGui::GetBackgroundDrawList(), gui.body(), 19.0f * s, ImVec2(36.0f * s, 80.0f * s), 0.0f, withAlpha(kInk, 0.88f),
             kWhite, t.c_str());
    }

    // ---- Bottom right: spin and power in one gauge ----
    cueGauge(m, act, gui, s);

    // ---- Bottom left: the control hint, for the first few shots ----
    if (m.hintAlpha > 0.0f && !m.hint.empty())
        chip(ImGui::GetBackgroundDrawList(), gui.body(), 20.0f * s, ImVec2(36.0f * s, disp.y - 54.0f * s), 0.0f,
             withAlpha(kInk, 0.88f * m.hintAlpha), withAlpha(kWhite, m.hintAlpha), m.hint.c_str());

    // ---- Under the score bar: one prompt at a time, then messages ----
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const float ps = ScoreBarLayout::kPromptText * s, ph = ScoreBarLayout::kPromptHeight * s;
    const auto prompt = [&](const char* str, ImU32 back, ImU32 fore, float alpha) {
        chip(bg, gui.body(), ps, ImVec2(disp.x * 0.5f, top + ph * 0.5f), 0.5f, withAlpha(back, alpha), withAlpha(fore, alpha), str);
        top += ph + 8.0f * s;
    };
    if (m.replayPlaying) {
        ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, top), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20.0f * s, 10.0f * s));
        if (ImGui::Begin("##replay", nullptr, overlay)) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(vec(kRed), "%s", tr("hud|Replay"));
            ImGui::SameLine();
            const float frac = m.replayDuration > 0.0 ? static_cast<float>(m.replayT / m.replayDuration) : 0.0f;
            const float line = ImGui::GetFrameHeight(), bar = 10.0f * s, y = ImGui::GetCursorPosY();
            ImGui::SetCursorPosY(y + (line - bar) * 0.5f);
            ImGui::ProgressBar(std::clamp(frac, 0.0f, 1.0f), ImVec2(240.0f * s, bar), "");
            ImGui::SameLine();
            ImGui::SetCursorPosY(y);
            const bool half = m.replaySpeed < 0.75;
            const auto speed = [&](const char* label, bool on) {
                return theme::button(label, ImVec2(0, 0), on ? kBlue : kPaper, on ? kBlueHover : kPaperHover, on ? kWhite : kInk);
            };
            if (onPad) {
                ImGui::TextUnformatted(padText(PadSymbol::X, *gui.pad()).c_str());
                ImGui::SameLine();
            }
            if (speed("0.5x", half)) act.replayHalf = true;
            ImGui::SameLine();
            if (speed("1x", !half)) act.replayFull = true;
            ImGui::SameLine();
            if (theme::button(label(tr("Stop"), PadSymbol::B).c_str(), ImVec2(0, 0), kInk, kInkHover, kWhite)) act.replayStop = true;
            top += ImGui::GetWindowHeight() + 8.0f * s;
        }
        ImGui::End();
        ImGui::PopStyleVar();
    } else if (m.aiThinking) {
        // The label's own pill fills up as the search runs
        const std::string label = trf("{0} is studying the table", {m.thinker});
        const char* str = label.c_str();
        const float w = chipWidth(gui.body(), ps, str), x = (disp.x - w) * 0.5f;
        bg->AddRectFilled(ImVec2(x, top), ImVec2(x + w, top + ph), kInk, ph * 0.5f);
        bg->PushClipRect(ImVec2(x, top), ImVec2(x + w * std::clamp(static_cast<float>(m.aiProgress), 0.0f, 1.0f), top + ph), true);
        bg->AddRectFilled(ImVec2(x, top), ImVec2(x + w, top + ph), kBlue, ph * 0.5f);
        bg->PopClipRect();
        theme::text(bg, gui.body(), ps, ImVec2(disp.x * 0.5f, top + ph * 0.5f), 0.5f, kWhite, str);
        top += ph + 8.0f * s;
    } else if (m.placingCueBall) {
        if (m.placementValid)
            prompt(placeHint(gui.pad()).c_str(), kGreen, kWhite, 1.0f);
        else
            prompt(tr("Ball in hand: that spot is not allowed"), kRed, kWhite, 1.0f);
    } else if (banner) {
        prompt(m.banner.c_str(), kInk, kWhite, m.bannerAlpha);
    }
    if (m.strokeArmed) {
        ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, disp.y - 28.0f * s), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 24.0f * s);
        if (ImGui::Begin("##cancel", nullptr, overlay | ImGuiWindowFlags_NoBackground))
            if (theme::button(label(tr("Cancel shot  (RMB / Esc)"), PadSymbol::B).c_str(), ImVec2(0, 48.0f * s), kRed, rgb(222, 48, 60), kWhite)) act.cancelShot = true;
        ImGui::End();
        ImGui::PopStyleVar(2);
    }

    miscuePanel(m.miscue, gui, 170.0f * s, s);
    toastsPanel(toasts, gui, top, s);
    return act;
}

} // namespace snooker::ui
