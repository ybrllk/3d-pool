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

// The part of the ball the cue cannot get down to, dark
void blockedPart(ImDrawList* dl, ImVec2 c, float R, const CueRoom& room, double raisedDeg, float alpha) {
    constexpr int kSteps = 48;
    float x[kSteps + 1], top[kSteps + 1];
    float highest = -1.0f;
    for (int i = 0; i <= kSteps; ++i) {
        x[i] = -std::cos(3.14159265f * static_cast<float>(i) / kSteps); // Closer together where the rim is steep
        const float edge = std::sqrt(std::max(0.0f, 1.0f - x[i] * x[i]));
        top[i] = std::clamp(static_cast<float>(room.reach(x[i], raisedDeg)), -edge, edge);
        if (std::abs(x[i]) < 0.7f) highest = std::max(highest, top[i]);
    }
    if (highest < -static_cast<float>(kMaxTipOffset)) return; // Lower than any tip goes
    const ImU32 dark = withAlpha(rgb(72, 78, 98), alpha);
    const ImDrawListFlags was = dl->Flags;
    dl->Flags &= ~ImDrawListFlags_AntiAliasedFill; // No seams between the strips
    for (int i = 0; i < kSteps; ++i) {
        const float e0 = std::sqrt(std::max(0.0f, 1.0f - x[i] * x[i])), e1 = std::sqrt(std::max(0.0f, 1.0f - x[i + 1] * x[i + 1]));
        if (top[i] <= -e0 && top[i + 1] <= -e1) continue;
        dl->AddQuadFilled(ImVec2(c.x + x[i] * R, c.y - top[i] * R), ImVec2(c.x + x[i + 1] * R, c.y - top[i + 1] * R),
                          ImVec2(c.x + x[i + 1] * R, c.y + e1 * R), ImVec2(c.x + x[i] * R, c.y + e0 * R), dark);
    }
    dl->Flags = was;
}

// The cue ball seen from the cue: the circle the tip holds in, what is out of reach, and the tip
void tipBall(ImDrawList* dl, ImVec2 c, float R, double tipX, double tipY, double safe, float alpha = 1.0f, const CueRoom& room = {},
             double raisedDeg = 0.0) {
    const ImU32 cols[] = {kGreen, kAmber, kRed};
    const ImU32 col = withAlpha(cols[static_cast<int>(tipRisk(tipX, tipY, safe))], alpha);
    const ImU32 line = withAlpha(rgb(195, 199, 211), alpha);
    const float reach = R * static_cast<float>(kMaxTipOffset), hold = R * static_cast<float>(safe);
    dl->AddCircleFilled(c, R, withAlpha(kWhite, alpha));
    dl->AddCircleFilled(c, hold, withAlpha(rgb(217, 239, 223), alpha));
    dl->AddLine(ImVec2(c.x - reach, c.y), ImVec2(c.x + reach, c.y), line, R * 0.025f);
    dl->AddLine(ImVec2(c.x, c.y - reach), ImVec2(c.x, c.y + reach), line, R * 0.025f);
    blockedPart(dl, c, R, room, raisedDeg, alpha);
    dl->AddCircle(c, hold, col, 0, R * 0.05f);
    dl->AddCircleFilled(ImVec2(c.x + static_cast<float>(tipX) * R, c.y - static_cast<float>(tipY) * R), R * 0.115f, col);
}

// How good the line to a friend is, as on a phone. p: bottom left
void signalBars(ImDrawList* dl, ImVec2 p, int bars, float s) {
    for (int k = 0; k < 4; ++k) {
        const float x = p.x + static_cast<float>(k) * 6.0f * s, h = (5.0f + 4.0f * static_cast<float>(k)) * s;
        dl->AddRectFilled(ImVec2(x, p.y - h), ImVec2(x + 4.0f * s, p.y), k < bars ? (bars > 1 ? kWhite : kAmber) : withAlpha(kWhite, 0.3f), 1.5f * s);
    }
}

} // namespace

bool Hud::spinDial(const char* id, double& tipX, double& tipY, double safe, float R, bool interactive, const CueRoom& room, double raisedDeg) {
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
    tipBall(dl, c, R, tipX * k, tipY * k, safe, 1.0f, room, raisedDeg);
    return edited;
}

float Hud::scoreBar(const HudModel& m, const ImGuiRaylibBackend& gui, float s, bool hideFacts) {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const bool snooker = m.mode == GameRulesetType::Snooker;
    const bool nine = isNineBall(m.mode);
    const int players = m.players[1].name.empty() ? 1 : 2;
    const ScoreBarLayout L = scoreBarLayout(disp.x, s, players, m.shotClockOn || snooker || nine);
    if (m.resultShown) return L.bottom;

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
        const bool online = p.bars >= 0;
        const std::string under = online && p.tag.empty() ? std::string(tr("Online")) : p.tag;
        const bool tag = (p.tray.empty() || online) && !under.empty();
        const bool second = tag || pips.total > 0;
        const float barsW = online ? 30.0f * s : 0.0f;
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
            const float w = static_cast<float>(pips.total) * 20.0f * s + 6.0f * s;
            if (online) signalBars(dl, ImVec2(mirror ? edge - w - barsW : edge + w, y2 + 9.0f * s), p.bars, s);
        } else if (tag) {
            const float mark = barsW, ts = fitSize(gui.body(), 22.0f * s, room - mark, under.c_str());
            const float tw = textWidth(gui.body(), ts, under.c_str());
            theme::text(dl, gui.body(), ts, ImVec2(mirror ? edge : edge + mark, y2), align, withAlpha(kWhite, 0.85f), under.c_str());
            if (online) signalBars(dl, ImVec2(mirror ? edge - tw - mark : edge, y2 + 9.0f * s), p.bars, s);
        }
        if (m.matchPoint.player[i] && !m.matchPoint.both()) // Hangs off the pill's outer end
            chip(dl, gui.bold(), 21.0f * s, ImVec2(mirror ? r.right() - 30.0f * s : r.x + 30.0f * s, r.bottom() + 16.0f * s), mirror ? 1.0f : 0.0f,
                 kAmber, kInk, tr("Match point"));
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
    if (m.matchPoint.both()) facts.push_back({decidingLine(m.mode), kAmber, kInk});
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

float Hud::trainingCard(const HudModel& m, HudActions& act, const ImGuiRaylibBackend& gui, float s) {
    const TrainingCard& t = *m.training;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float x = 44.0f * s;
    if (t.lesson) {
        const float w = kTrainingCardEnd * s - x, in = 34.0f * s, room = w - in * 2.0f, top = 40.0f * s;
        const float textH = theme::paragraphHeight(gui.body(), 26.0f * s, room, t.text.c_str());
        const float h = 142.0f * s + textH;
        dl->AddRectFilled(ImVec2(x, top), ImVec2(x + w, top + h), kBlue, 30.0f * s);
        theme::text(dl, gui.body(), 21.0f * s, ImVec2(x + in, top + 40.0f * s), 0.0f, withAlpha(kWhite, 0.8f), t.counter.c_str());
        ImFont* f = gui.display(48.0f * s);
        theme::text(dl, f, theme::fitSize(f, 48.0f * s, room, t.title.c_str()), ImVec2(x + in, top + 82.0f * s), 0.0f, kWhite, t.title.c_str());
        theme::paragraph(dl, gui.body(), 26.0f * s, ImVec2(x + in, top + 114.0f * s), room, kWhite, t.text.c_str());

        // Under it, the way past this lesson
        if (t.skip.empty()) return top + h + 16.0f * s;
        const std::string skip = gui.pad() ? keyLabel(t.skip.c_str(), true, padText(PadSymbol::View, *gui.pad())) : t.skip + "  (N)";
        const float bh = 46.0f * s, y = top + h + 18.0f * s;
        ImGui::SetNextWindowPos(ImVec2(x, y), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, bh * 0.5f);
        if (ImGui::Begin("##skip", nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBackground))
            if (theme::button((skip + "###skip").c_str(), ImVec2(0.0f, bh), kWhite, kPaperHover, kInk)) act.skipLesson = true;
        ImGui::End();
        ImGui::PopStyleVar(2);
        return y + bh + 16.0f * s;
    }

    // A drill: its ball, its name and how the tries went, in one dark pill
    const float h = 82.0f * s, y = 40.0f * s, cy = y + h * 0.5f, R = 28.0f * s;
    ImFont* f = gui.display(36.0f * s);
    const float nameW = textWidth(f, 36.0f * s, t.title.c_str()), step = 36.0f * s, dot = 13.0f * s;
    const float right = t.run.empty() ? step * static_cast<float>(t.tries.size()) - (step - dot * 2.0f) : textWidth(gui.bold(), 34.0f * s, t.run.c_str());
    const float on = t.snooker ? 58.0f * s : 0.0f;
    const float nx = x + 14.0f * s + R * 2.0f + 20.0f * s, tx = nx + nameW + 32.0f * s + on, w = tx + right + 34.0f * s - x;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), withAlpha(kInk, 0.94f), h * 0.5f);
    const ImVec2 bc(x + 14.0f * s + R, cy);
    if (t.number == 8) dl->AddCircle(bc, R + 1.0f * s, withAlpha(kWhite, 0.5f), 0, 2.0f * s); // The black on a dark pill
    theme::ball(dl, gui.bold(), bc, R, t.number, kWhite);
    theme::text(dl, f, 36.0f * s, ImVec2(nx, cy), 0.0f, kWhite, t.title.c_str());
    if (t.snooker) {
        const ImVec2 c(tx - on + 20.0f * s, cy);
        if (m.ballOn.kind == BallOnKind::AnyColour) colourWheel(dl, c, 20.0f * s);
        else if (m.ballOn.kind == BallOnKind::Colour) {
            dl->AddCircleFilled(c, 22.0f * s, kWhite);
            theme::ball(dl, gui.bold(), c, 20.0f * s, 0, snookerBallColor(static_cast<BallColor>(m.ballOn.value)));
        }
    }
    if (!t.run.empty()) theme::text(dl, gui.bold(), 34.0f * s, ImVec2(tx, cy), 0.0f, kWhite, t.run.c_str());
    for (std::size_t i = 0; i < t.tries.size(); ++i) {
        const ImVec2 c(tx + dot + step * static_cast<float>(i), cy);
        if (t.tries[i] == TrainingCard::Dot::Left) dl->AddCircle(c, dot - 1.5f * s, withAlpha(kWhite, 0.6f), 0, 3.0f * s);
        else dl->AddCircleFilled(c, dot, t.tries[i] == TrainingCard::Dot::Good ? rgb(44, 184, 114) : rgb(120, 124, 140));
    }
    const float ts = 22.0f * s, ty = y + h + 12.0f * s;
    chip(dl, gui.body(), ts, ImVec2(x, ty + ts * 0.95f), 0.0f, withAlpha(kInk, 0.94f), kWhite, t.text.c_str());
    return ty + ts * 1.9f + 14.0f * s;
}

void Hud::tipPointer(const HudModel& m, const ImGuiRaylibBackend& gui, ImVec2 dial, float ballRadius, float s) {
    const TrainingCard& t = *m.training;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 at(dial.x + static_cast<float>(t.tip->x) * ballRadius, dial.y - static_cast<float>(t.tip->z) * ballRadius);
    const bool there = std::hypot(m.tipX - t.tip->x, m.tipY - t.tip->z) < 0.09;
    dl->AddCircle(at, 17.0f * s, there ? kGreen : kAmber, 0, 5.0f * s);
    if (there) return;
    const char* label = tr("Aim the tip here");
    const float size = 26.0f * s, h = 78.0f * s, w = std::max(textWidth(gui.bold(), size, label), textWidth(gui.body(), 20.0f * s, t.tipKeys.c_str())) + 56.0f * s;
    const ImVec2 c(dial.x - 150.0f * s, dial.y - 196.0f * s);
    dl->AddRectFilled(ImVec2(c.x - w * 0.5f, c.y - h * 0.5f), ImVec2(c.x + w * 0.5f, c.y + h * 0.5f), kAmber, 26.0f * s);
    theme::text(dl, gui.bold(), size, ImVec2(c.x, c.y - 13.0f * s), 0.5f, kInk, label);
    theme::text(dl, gui.body(), 20.0f * s, ImVec2(c.x, c.y + 18.0f * s), 0.5f, kInk, t.tipKeys.c_str());
    // From the label round to the ring
    const ImVec2 from(c.x, c.y + h * 0.5f), to(at.x - 22.0f * s, at.y), bend(c.x + 6.0f * s, at.y - 4.0f * s);
    dl->AddBezierQuadratic(from, bend, to, kAmber, 5.0f * s);
    const float ex = to.x - bend.x, ey = to.y - bend.y, len = std::max(1.0f, std::hypot(ex, ey));
    const ImVec2 u(ex / len, ey / len), n(-u.y, u.x);
    const float a = 15.0f * s;
    const ImVec2 head[3] = {ImVec2(to.x - u.x * a + n.x * a * 0.7f, to.y - u.y * a + n.y * a * 0.7f), to,
                            ImVec2(to.x - u.x * a - n.x * a * 0.7f, to.y - u.y * a - n.y * a * 0.7f)};
    dl->AddPolyline(head, 3, kAmber, 0, 5.0f * s);
}

void Hud::cueGauge(const HudModel& m, HudActions& act, const ImGuiRaylibBackend& gui, float s) {
    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float D = kGaugeSize * s, ringW = 32.0f * s;
    const float R = D * 0.5f - ringW; // Cue ball (spin)
    const float left = 150.0f * s;    // Room for the read-outs beside the ring
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar;
    const auto [midX, midY] = dialCentre(disp.x, disp.y);
    ImGui::SetNextWindowPos(ImVec2(midX, midY), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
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
        if (m.powerLimit < 1.0) { // Closed from here on
            constexpr float kTop = -1.5707963f;
            const float from = kTop + 6.2831853f * static_cast<float>(m.powerLimit), mid = D * 0.5f - ringW * 0.5f;
            dl->PathArcTo(c, mid, from, kTop + 6.2831853f);
            dl->PathStroke(rgb(74, 77, 92), 0, ringW);
            const ImVec2 out(std::cos(from), std::sin(from));
            dl->AddLine(ImVec2(c.x + out.x * (mid - ringW * 0.5f), c.y + out.y * (mid - ringW * 0.5f)), ImVec2(c.x + out.x * D * 0.5f, c.y + out.y * D * 0.5f), kWhite, 5.0f * s);
        }
        ImGui::SetCursorScreenPos(ImVec2(c.x - R, c.y - R));
        double tx = m.tipX, ty = m.tipY;
        if (spinDial("##spin", tx, ty, m.safeTip, R, !m.simulating && !m.opponentTurn, m.room, m.raisedDeg)) {
            act.spinEdited = true;
            act.spinX = tx;
            act.spinY = ty;
        }
        if (ImGui::IsItemHovered() && !ImGui::IsItemActive()) // Beside the dial: over it, it hid the power, and Play leaves the pointer there
            chip(ImGui::GetForegroundDrawList(), gui.body(), 19.0f * s, ImVec2(wp.x - 14.0f * s, c.y), 1.0f, withAlpha(kInk, 0.88f), kWhite, tr("Spin: drag the tip; double-click to centre (W A S D)"));

        // Read-outs over the ring's lower left: power, and the cue's angle above it
        dl->PushClipRect(ImVec2(wp.x - left - 200.0f * s, wp.y - 160.0f * s), ImVec2(wp.x + D + kGaugeEdge * s, wp.y + D), false);
        char line[64];
        std::snprintf(line, sizeof(line), "%.0f%%", m.power * 100.0);
        const ImVec2 pr(wp.x + 56.0f * s, wp.y + D - 30.0f * s);
        const float pw = 116.0f * s, ph = 60.0f * s;
        dl->AddRectFilled(ImVec2(pr.x - pw, pr.y - ph * 0.5f), ImVec2(pr.x, pr.y + ph * 0.5f), kInk, ph * 0.5f);
        theme::text(dl, gui.display(44.0f * s), 44.0f * s, ImVec2(pr.x - pw * 0.5f, pr.y), 0.5f, kWhite, line);
        const std::string raised = cueRaisedText(m.canShoot, m.elevationDeg, m.minElevationDeg);
        if (m.canShoot && tipRisk(m.tipX, m.tipY, m.safeTip) == TipRisk::Slips)
            chip(dl, gui.body(), 19.0f * s, ImVec2(c.x, wp.y - 24.0f * s), 0.5f, kRed, kWhite, tr("The tip will slip"));
        else if (m.canShoot && m.tipBlocked)
            chip(dl, gui.body(), 19.0f * s, ImVec2(c.x, wp.y - 24.0f * s), 0.5f, kAmber, kInk, tr("Raise the cue to hit lower"));
        else if (m.training && m.training->tip && m.canShoot)
            tipPointer(m, gui, c, R, s);
        if (!raised.empty())
            chip(dl, gui.body(), 19.0f * s, ImVec2(wp.x - pw + 44.0f * s, pr.y), 1.0f, withAlpha(kInk, 0.88f), kWhite, raised.c_str());
        dl->PopClipRect();
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void Hud::toastsPanel(const ToastQueue& toasts, const ImGuiRaylibBackend& gui, float top, float leftEnd, float s) {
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
        const bool moment = t.kind == ToastKind::Moment;
        if (moment) bg = kAmber;
        const float size = (moment ? 40.0f : 24.0f) * s, h = size * 1.9f;
        ImFont* f = moment ? gui.bold() : gui.body();
        chip(dl, f, size, ImVec2(centreClearOf(leftEnd, disp.x, chipWidth(f, size, t.text.c_str())), y + h * 0.5f - (1.0f - slide) * 16.0f * s), 0.5f, withAlpha(bg, a),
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

    if (!m.winningShot.empty()) { // Nothing but the score, the shot and a way past it
        scoreBar(m, gui, s, true);
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        const float size = 76.0f * s, h = 112.0f * s, y = disp.y - 118.0f * s;
        ImFont* f = gui.display(size);
        const float w = textWidth(f, size, m.winningShot.c_str()) + 104.0f * s;
        dl->AddRectFilled(ImVec2((disp.x - w) * 0.5f, y - h * 0.5f), ImVec2((disp.x + w) * 0.5f, y + h * 0.5f), kAmber, h * 0.5f);
        theme::text(dl, f, size, ImVec2(disp.x * 0.5f, y), 0.5f, kInk, m.winningShot.c_str());
        ImGui::SetNextWindowPos(ImVec2(disp.x - 44.0f * s, disp.y - 92.0f * s), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 26.0f * s);
        if (ImGui::Begin("##winning", nullptr, overlay | ImGuiWindowFlags_NoBackground))
            if (theme::button(label(tr("Skip  (Space)"), PadSymbol::A).c_str(), ImVec2(0, 52.0f * s), kWhite, kPaperHover, kInk)) act.replayStop = true;
        ImGui::End();
        ImGui::PopStyleVar(2);
        return act;
    }

    const bool banner = !m.banner.empty() && m.bannerAlpha > 0.0f && !m.simulating;
    const bool prompting = m.replayPlaying || !m.aiLine.empty() || m.placingCueBall || m.moving != Moving::Off || banner;
    // An exercise has no score, and its card is at the side: prompts start at the top
    const float cardEnd = m.training ? trainingCard(m, act, gui, s) : 170.0f * s;
    float top = m.training ? 56.0f * s : scoreBar(m, gui, s, m.besideCard || (m.overhead && prompting));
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
        chip(ImGui::GetBackgroundDrawList(), gui.body(), 19.0f * s, ImVec2(36.0f * s, m.training ? disp.y - 104.0f * s : 80.0f * s), 0.0f, withAlpha(kInk, 0.88f),
             kWhite, t.c_str());
    }

    // ---- Bottom right: spin and power in one gauge ----
    if (m.dial) cueGauge(m, act, gui, s);

    // ---- Bottom left: the control hint, for the first few shots ----
    if (m.hintAlpha > 0.0f && !m.hint.empty())
        chip(ImGui::GetBackgroundDrawList(), gui.body(), 20.0f * s, ImVec2(36.0f * s, disp.y - 54.0f * s), 0.0f,
             withAlpha(kInk, 0.88f * m.hintAlpha), withAlpha(kWhite, m.hintAlpha), m.hint.c_str());

    // ---- Under the score bar: one prompt at a time, then messages ----
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const float ps = ScoreBarLayout::kPromptText * s, ph = ScoreBarLayout::kPromptHeight * s;
    const float leftEnd = m.training ? (kTrainingCardEnd + 16.0f) * s : 0.0f; // Of the card, which is wide in a small window
    const auto prompt = [&](const char* str, ImU32 back, ImU32 fore, float alpha) {
        chip(bg, gui.body(), ps, ImVec2(centreClearOf(leftEnd, disp.x, chipWidth(gui.body(), ps, str)), top + ph * 0.5f), 0.5f, withAlpha(back, alpha), withAlpha(fore, alpha), str);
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
    } else if (!m.aiLine.empty()) {
        // The label's own pill fills up as it studies, then as it lines up
        const char* str = m.aiLine.c_str();
        const float w = chipWidth(gui.body(), ps, str), mid = centreClearOf(leftEnd, disp.x, w), x = mid - w * 0.5f;
        bg->AddRectFilled(ImVec2(x, top), ImVec2(x + w, top + ph), kInk, ph * 0.5f);
        bg->PushClipRect(ImVec2(x, top), ImVec2(x + w * std::clamp(static_cast<float>(m.aiProgress), 0.0f, 1.0f), top + ph), true);
        bg->AddRectFilled(ImVec2(x, top), ImVec2(x + w, top + ph), kBlue, ph * 0.5f);
        bg->PopClipRect();
        theme::text(bg, gui.body(), ps, ImVec2(mid, top + ph * 0.5f), 0.5f, kWhite, str);
        top += ph + 8.0f * s;
    } else if (m.moving != Moving::Off) {
        prompt(movingHint(m.moving, gui.pad()).c_str(), m.moving == Moving::NoRoom ? kRed : kGreen, kWhite, 1.0f);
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

    miscuePanel(m.miscue, gui, cardEnd, s);
    toastsPanel(toasts, gui, top, leftEnd, s);
    return act;
}

} // namespace snooker::ui
