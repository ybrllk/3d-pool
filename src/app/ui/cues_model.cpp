#include "app/ui/cues_model.hpp"

#include "app/text/strings.hpp"

#include <algorithm>

namespace snooker::ui {

using text::tr;

namespace {
constexpr float kEdge = 44.0f, kCard = 242.0f, kCardGap = 12.0f; // At scale 1
} // namespace

float stripMax(int cards, float cardWidth, float width, float scale) {
    const float all = (static_cast<float>(cards) * (cardWidth + kCardGap) - kCardGap + 2.0f * kEdge) * scale;
    return std::max(0.0f, all - width);
}

float stripTo(int card, int cards, float cardWidth, float scroll, float width, float scale) {
    const float x = static_cast<float>(card) * (cardWidth + kCardGap) * scale; // From the first card on
    const float least = x + (2.0f * kEdge + cardWidth) * scale - width;
    return std::clamp(std::clamp(scroll, std::min(least, x), x), 0.0f, stripMax(cards, cardWidth, width, scale));
}

UiRect stripCard(int card, float cardWidth, float scale, float scroll, float y, float height) {
    return {(kEdge + static_cast<float>(card) * (cardWidth + kCardGap)) * scale - scroll, y, cardWidth * scale, height};
}

float maxScroll(float width, float scale) { return stripMax(cues::kStyles, kCard, width, scale); }
float scrollTo(int style, float scroll, float width, float scale) { return stripTo(style, cues::kStyles, kCard, scroll, width, scale); }

CuesLayout cuesLayout(float width, float height, float scale, float scroll) {
    CuesLayout l{};
    const float s = scale, edge = kEdge * s, right = width - edge;
    const float barH = 252.0f * s;
    l.bar = {0.0f, height - barH, width, barH};
    l.stage = {0.0f, 0.0f, width, l.bar.y};
    l.home = {right - 156.0f * s, 36.0f * s, 156.0f * s, 46.0f * s};

    const float arrow = 58.0f * s, middle = l.stage.h * 0.5f - arrow * 0.5f;
    l.prev = {24.0f * s, middle, arrow, arrow};
    l.next = {width - 24.0f * s - arrow, middle, arrow, arrow};
    const float inner = l.prev.right() + 34.0f * s;
    l.name = {inner, 124.0f * s, std::min(width * 0.6f, 900.0f * s), 96.0f * s};

    const float buttonH = 78.0f * s, y = l.stage.bottom() - 40.0f * s - buttonH;
    l.use = {right - 350.0f * s, y, 350.0f * s, buttonH};
    l.tryIt = {l.use.x - 14.0f * s - 270.0f * s, y, 270.0f * s, buttonH};

    const float pillH = 46.0f * s, pillY = l.bar.y + 20.0f * s;
    float x = edge;
    for (UiRect& r : l.types) {
        r = {x, pillY, 158.0f * s, pillH};
        x = r.right() + 10.0f * s;
    }
    l.useAll = {right - 260.0f * s, pillY, 260.0f * s, pillH};
    for (int i = 0; i < cues::kStyles; ++i)
        l.strip.push_back(stripCard(i, kCard, s, scroll, l.bar.y + 86.0f * s, 142.0f * s));
    return l;
}

CuesView cuesView(const items::Holdings& mine, const cues::CueSet& used, const cues::Choice& shown) {
    static constexpr std::array<text::Key, cues::kTypes> kWhole{"Playing cue", "Break cue", "Jump cue", "Snooker cue"};
    CuesView v{};
    const cues::Style& style = cues::styles()[static_cast<std::size_t>(shown.style)];
    v.name = tr(style.name);
    v.family = cues::familyName(style.family);
    v.type = tr(kWhole[static_cast<std::size_t>(shown.type)]);
    v.owned = cues::owned(mine, shown.style, shown.type);
    v.how = cues::howToGet(mine, shown.style, shown.type);
    v.sold = !v.owned && (style.need.how == items::How::Chalk || style.need.how == items::How::Gold);
    const cues::CueSet now = cues::usable(mine, used);
    v.inUse = now[static_cast<std::size_t>(shown.type)] == shown.style;
    v.allInUse = std::all_of(now.begin(), now.end(), [&](int i) { return i == shown.style; });
    v.canAll = cues::usable(mine, useAllFour(mine, used, shown.style)) != now;
    return v;
}

cues::CueSet useAllFour(const items::Holdings& mine, cues::CueSet used, int style) {
    for (int t = 0; t < cues::kTypes; ++t)
        if (cues::owned(mine, style, static_cast<cues::Type>(t))) used[static_cast<std::size_t>(t)] = style;
    return used;
}

} // namespace snooker::ui
