#include "app/ui/rank_view.hpp"

#include "app/card/rank_art.hpp"
#include "app/text/strings.hpp"
#include "app/ui/theme.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::ui {

using namespace theme;
using text::tr;
using text::trf;

namespace {

constexpr float kPi = 3.14159265f;
ImU32 of(cues::Rgb c, float a = 1.0f) { return withAlpha(rgb(c.r, c.g, c.b), a); }

// Beams from the middle outwards, bright at the root and gone at the end.
void beams(ImDrawList* dl, ImVec2 c, float reach, int many, float turn, ImU32 col) {
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    dl->PrimReserve(many * 3, many * 3);
    auto first = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
    for (int i = 0; i < many; ++i) {
        const float a = (turn + 360.0f * static_cast<float>(i) / static_cast<float>(many)) * kPi / 180.0f, half = kPi / static_cast<float>(many) * 0.42f, far = reach * (i % 2 == 0 ? 1.0f : 0.78f);
        dl->PrimWriteVtx(c, uv, col);
        dl->PrimWriteVtx(ImVec2(c.x + far * std::cos(a - half), c.y + far * std::sin(a - half)), uv, withAlpha(col, 0.0f));
        dl->PrimWriteVtx(ImVec2(c.x + far * std::cos(a + half), c.y + far * std::sin(a + half)), uv, withAlpha(col, 0.0f));
        for (int k = 0; k < 3; ++k) dl->PrimWriteIdx(first++);
    }
}

} // namespace

void drawMote(ImDrawList* dl, const Mote& m, ImVec2 at, float across, ImU32 colour, ImU32 light) {
    const float r = 0.5f * m.size * across, a = m.turn * kPi / 180.0f;
    if (r < 0.3f || m.alpha <= 0.0f) return;
    const auto p = [&](float x, float y) { return ImVec2(at.x + r * (x * std::cos(a) - y * std::sin(a)), at.y + r * (x * std::sin(a) + y * std::cos(a))); };
    switch (m.kind) {
        case Mote::Kind::Dust: dl->AddCircleFilled(at, r, withAlpha(colour, 0.7f * m.alpha)); break;
        case Mote::Kind::Spark:
            softLight(dl, at, 2.6f * r, 2.6f * r, withAlpha(colour, 0.7f * m.alpha));
            dl->AddCircleFilled(at, 0.55f * r, withAlpha(light, m.alpha));
            break;
        case Mote::Kind::Star: {
            softLight(dl, at, 1.5f * r, 1.5f * r, withAlpha(colour, 0.55f * m.alpha));
            for (const float turn : {0.0f, 1.0f}) {
                const ImVec2 q[4] = {turn > 0.0f ? p(-1.0f, 0.0f) : p(0.0f, -1.5f), turn > 0.0f ? p(0.0f, -0.16f) : p(0.16f, 0.0f), turn > 0.0f ? p(1.0f, 0.0f) : p(0.0f, 1.5f), turn > 0.0f ? p(0.0f, 0.16f) : p(-0.16f, 0.0f)};
                dl->AddConvexPolyFilled(q, 4, withAlpha(light, m.alpha));
            }
            break;
        }
        case Mote::Kind::Petal: {
            const ImVec2 q[4] = {p(0.0f, -1.2f), p(0.55f, 0.0f), p(0.0f, 1.2f), p(-0.55f, 0.0f)};
            dl->AddConvexPolyFilled(q, 4, withAlpha(colour, 0.9f * m.alpha));
            dl->AddLine(q[0], q[2], withAlpha(light, 0.8f * m.alpha), std::max(1.0f, 0.18f * r));
            break;
        }
    }
}

void rankEmblem(ImDrawList* dl, const ImGuiRaylibBackend& gui, CardView& cards, const rank::Place& place, ImVec2 c, float across, double t, const EmblemLook& look) {
    const card::TierColours& k = card::coloursOf(place.tier);
    const Aura a = look.aura ? auraOf(place.tier, t) : Aura{};
    const ImU32 glow = of(k.glow, look.alpha);
    if (a.light > 0.0f) softLight(dl, c, 0.72f * across, 0.72f * across, withAlpha(glow, a.light * look.alpha));
    if (a.rays > 0) beams(dl, c, 0.74f * across, a.rays, a.turn, withAlpha(glow, 0.36f * look.alpha));

    const float u = across / card::kEmblem;
    if (const unsigned int picture = cards.emblem(place.tier, across); picture != 0) {
        dl->AddImage(static_cast<ImTextureID>(picture), ImVec2(c.x - 0.5f * across, c.y - 0.5f * across), ImVec2(c.x + 0.5f * across, c.y + 0.5f * across), ImVec2(0, 0), ImVec2(1, 1), withAlpha(kWhite, look.alpha));
        const ImVec2 b(c.x + (card::kEmblemX - 0.5f * card::kEmblem) * u, c.y + (card::kEmblemY - 0.5f * card::kEmblem) * u);
        const float size = 62.0f * u;
        if (size > 4.0f) theme::text(dl, gui.display(size), size, ImVec2(b.x, b.y - 0.5f * u), 0.5f, withAlpha(kInk, look.alpha), std::to_string(card::ballOf(place.tier)).c_str());
    }
    for (const Mote& m : a.list()) {
        Mote lit = m;
        lit.alpha *= look.alpha;
        drawMote(dl, lit, ImVec2(c.x + m.x * across, c.y + m.y * across), across, of(k.glow), of(k.light));
    }
    if (look.pips && place.division > 0) { // More of them the higher the division
        const int many = 4 - place.division;
        const float r = 0.030f * across, gap = 0.092f * across, y = c.y + 0.485f * across;
        for (int i = 0; i < 3; ++i) {
            const ImVec2 at(c.x + (static_cast<float>(i) - 1.0f) * gap, y);
            const ImVec2 outer[4] = {{at.x, at.y - 1.5f * r}, {at.x + 1.5f * r, at.y}, {at.x, at.y + 1.5f * r}, {at.x - 1.5f * r, at.y}};
            dl->AddConvexPolyFilled(outer, 4, withAlpha(kInk, look.alpha));
            const ImVec2 inner[4] = {{at.x, at.y - r}, {at.x + r, at.y}, {at.x, at.y + r}, {at.x - r, at.y}};
            dl->AddConvexPolyFilled(inner, 4, i < many ? of(k.bright, look.alpha) : withAlpha(kWhite, 0.20f * look.alpha));
        }
    }
}

void rankBar(ImDrawList* dl, const rank::Place& place, float fill, const UiRect& r) {
    const card::TierColours& k = card::coloursOf(place.tier);
    const float round = 0.5f * r.h, in = 0.18f * r.h;
    dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), rgb(0, 0, 0, 150), round);
    const float w = std::max(r.h - 2.0f * in, (r.w - 2.0f * in) * std::clamp(fill, 0.0f, 1.0f));
    if (fill <= 0.0f) return;
    const ImVec2 a(r.x + in, r.y + in), b(r.x + in + w, r.bottom() - in);
    dl->AddRectFilled(a, b, of(k.mid), round - in);
    dl->AddRectFilled(a, ImVec2(b.x, a.y + 0.45f * (b.y - a.y)), of(k.bright), round - in, ImDrawFlags_RoundCornersTop);
    softLight(dl, ImVec2(b.x - 0.3f * r.h, r.y + 0.5f * r.h), 1.5f * r.h, 1.1f * r.h, of(k.light, 0.55f));
}

void rankCardPicture(ImDrawList* dl, const ImGuiRaylibBackend& gui, CardView& cards, const RankCard& card, const UiRect& r, double t) {
    const card::TierColours& k = card::coloursOf(card.place.tier);
    const float s = gui.scale(), round = 26.0f * s;
    dl->AddRectFilled(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), of(k.deep), round);
    dl->PushClipRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), true);
    softLight(dl, ImVec2(r.x + 0.24f * r.w, r.y + 0.36f * r.h), 0.62f * r.w, 0.9f * r.h, of(k.ground, 0.95f));
    dl->PopClipRect();
    dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.right(), r.bottom()), of(k.mid), round, 0, 3.0f * s);

    const float across = (card.unfinished() ? 158.0f : 196.0f) * s; // Higher than its card
    rankEmblem(dl, gui, cards, card.place, ImVec2(r.x + 88.0f * s, r.y + (card.unfinished() ? 36.0f : 58.0f) * s), across, t);
    const float x = r.x + 176.0f * s, w = r.right() - 24.0f * s - x;
    ImFont* big = gui.display(38.0f * s);
    theme::text(dl, big, fitSize(big, 38.0f * s, w, card.name.c_str()), ImVec2(x, r.y + 42.0f * s), 0.0f, of(k.light), card.name.c_str());
    rankBar(dl, card.place, card.fill, {x, r.y + 72.0f * s, w, 16.0f * s});
    theme::text(dl, gui.bold(), fitSize(gui.bold(), 21.0f * s, w, card.points.c_str()), ImVec2(x, r.y + 108.0f * s), 0.0f, kWhite, card.points.c_str());
    if (!card.unfinished()) {
        const float room = r.w - 48.0f * s;
        theme::text(dl, gui.body(), fitSize(gui.body(), 22.0f * s, room, card.stakes.c_str()), ImVec2(r.x + 0.5f * r.w, r.bottom() - 32.0f * s), 0.5f, withAlpha(kWhite, 0.86f), card.stakes.c_str());
    }
}

bool drawRankChange(const rank::Change& change, double t, double aura, CardView& cards, const ImGuiRaylibBackend& gui) {
    const RankShow m = rankShow(change, t);
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float s = gui.scale();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    bool over = t >= kRankShow;
    if (ImGui::Begin("##rankchange", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const card::TierColours& k = card::coloursOf(m.place.tier);
        const float in = m.in * m.in * (3.0f - 2.0f * m.in);
        const ImU32 dark = rgb(5, 6, 13, static_cast<int>(214.0f * in));
        dl->AddRectFilled(ImVec2(0, 0), size, dark);
        const ImVec2 c(0.5f * size.x, 0.42f * size.y);
        softLight(dl, c, 0.55f * size.x, 0.62f * size.y, of(k.ground, 0.75f * in));

        const bool newTier = m.sinceNew >= 0.0 && change.newTier();
        const float pop = m.sinceNew >= 0.0 ? 0.16f * std::exp(-7.0f * static_cast<float>(m.sinceNew)) * std::cos(16.0f * static_cast<float>(m.sinceNew)) : 0.0f;
        const float across = 430.0f * s * (0.6f + 0.4f * in) * (1.0f + (newTier ? 1.6f : 0.7f) * pop);
        if (newTier) { // A ring of light runs outwards
            const float ring = static_cast<float>(std::clamp(m.sinceNew / 0.8, 0.0, 1.0));
            if (ring < 1.0f) dl->AddCircle(c, (0.3f + 1.4f * ring) * 430.0f * s, of(k.light, 0.8f * (1.0f - ring)), 96, 14.0f * s * (1.0f - ring) + 1.0f);
        }
        rankEmblem(dl, gui, cards, m.place, c, across, aura, {.alpha = in});

        const std::string name = rank::placeName(m.place);
        const char* above = m.sinceNew >= 0.0 ? (newTier ? tr("New rank") : tr("Up a division")) : change.won ? tr("Ranked match won") : tr("Ranked match lost");
        const ImU32 white = withAlpha(kWhite, in);
        theme::text(dl, gui.bold(), 30.0f * s, ImVec2(c.x, 0.10f * size.y), 0.5f, m.sinceNew >= 0.0 ? of(k.light, in) : white, above);
        ImFont* big = gui.display(86.0f * s);
        const float y = c.y + 268.0f * s;
        theme::text(dl, big, fitSize(big, 86.0f * s, 0.8f * size.x, name.c_str()), ImVec2(c.x, y), 0.5f, of(k.light, in), name.c_str());
        const float w = 470.0f * s;
        rankBar(dl, m.place, rankFill(m.place), {c.x - 0.5f * w, y + 58.0f * s, w, 24.0f * s});
        const int gained = m.points - change.before;
        const std::string points = rankPoints(m.place), moved = (change.after >= change.before ? "+" : "") + std::to_string(gained);
        theme::text(dl, gui.bold(), 27.0f * s, ImVec2(c.x - 0.5f * w, y + 108.0f * s), 0.0f, white, points.c_str());
        theme::text(dl, gui.bold(), 27.0f * s, ImVec2(c.x + 0.5f * w, y + 108.0f * s), 1.0f, change.after >= change.before ? of(k.bright, in) : withAlpha(rgb(255, 130, 130), in), moved.c_str());
        if (change.won && change.inARow > 1) {
            const std::string row = trf("{0} wins in a row", {std::to_string(change.inARow)});
            theme::text(dl, gui.body(), 23.0f * s, ImVec2(c.x, y + 108.0f * s), 0.5f, withAlpha(kWhite, 0.8f * in), row.c_str());
        }
        if (const int prize = newTier && change.won ? cues::rankPrize(m.place.tier) : 0; prize > 0) {
            const std::string cue = trf("New cue: {0}", {tr(cues::styles()[static_cast<std::size_t>(prize)].name)});
            theme::text(dl, gui.bold(), 27.0f * s, ImVec2(c.x, y + 150.0f * s), 0.5f, of(k.light, in), cue.c_str());
        }
        if (m.flash > 0.0f) dl->AddRectFilled(ImVec2(0, 0), size, withAlpha(kWhite, 0.85f * m.flash * m.flash));
        ImGui::SetCursorScreenPos(ImVec2(0, 0));
        const bool clicked = ImGui::InvisibleButton("on", size);
        const bool pressed = clicked || ImGui::IsKeyPressed(ImGuiKey_Space, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false);
        if (pressed && t > 0.3) over = true;
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
    return over;
}

void drawAllRanks(CardView& cards, const ImGuiRaylibBackend& gui) {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled(ImVec2(0, 0), size, rgb(14, 15, 26));
    const float w = 0.25f * size.x, h = 0.5f * size.y;
    for (int i = 0; i < rank::kTiers; ++i) {
        const rank::Place place{static_cast<rank::Tier>(i), i == rank::kTiers - 1 ? 0 : 3 - i % 3, 0};
        const card::TierColours& k = card::coloursOf(place.tier);
        const ImVec2 c((static_cast<float>(i % 4) + 0.5f) * w, (static_cast<float>(i / 4) + 0.45f) * h);
        softLight(dl, c, 0.62f * w, 0.62f * h, of(k.ground, 0.6f));
        rankEmblem(dl, gui, cards, place, c, 0.72f * std::min(w, h), 3.0 + 0.7 * i);
        theme::text(dl, gui.display(0.085f * h), 0.085f * h, ImVec2(c.x, c.y + 0.45f * h), 0.5f, of(k.light), rank::placeName(place).c_str());
    }
}

} // namespace snooker::ui
