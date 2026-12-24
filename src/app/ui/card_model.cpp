#include "app/ui/card_model.hpp"

#include "app/ui/cues_model.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::ui {

namespace {

constexpr float kEdge = 44.0f, kItem = 178.0f; // At scale 1

const card::Item& itemAt(card::Part part, int item) { return card::itemsOf(part)[static_cast<std::size_t>(item)]; }

} // namespace

CardFigures cardFigures(const moments::Records& r) {
    const auto number = [](int n, bool any) { return any ? std::to_string(n) : std::string("-"); };
    const bool played = r.played > 0;
    CardFigures f{};
    f.won = played ? std::to_string(static_cast<int>(std::lround(100.0 * r.won / r.played))) + "%" : "-";
    f.bestRun = number(r.bestRun, r.bestRun > 0);
    f.highBreak = number(r.highBreak, r.highBreak > 0);
    f.matches = number(r.played, played);
    f.matchesWon = number(r.won, played);
    f.cleared = number(r.racksCleared, played);
    return f;
}

CardLayout cardLayout(float width, float height, float scale, int items, float scroll) {
    CardLayout l{};
    const float s = scale, edge = kEdge * s, right = width - edge;
    const float barH = 260.0f * s;
    l.bar = {0.0f, height - barH, width, barH};
    l.stage = {0.0f, 0.0f, width, l.bar.y};
    l.home = {right - 156.0f * s, 36.0f * s, 156.0f * s, 46.0f * s};

    const float top = 128.0f * s, bottom = l.stage.bottom() - 34.0f * s, shape = 560.0f / 353.0f;
    const float cardW = std::min((bottom - top) * shape, std::min(width * 0.5f, 1000.0f * s));
    const float cardH = cardW / shape;
    l.card = {(width - cardW) * 0.5f, top + (bottom - top - cardH) * 0.5f, cardW, cardH};

    const float buttonW = 270.0f * s, buttonH = 62.0f * s, middle = l.card.y + cardH * 0.5f;
    const float leftX = (l.card.x - buttonW) * 0.5f, rightX = l.card.right() + (width - l.card.right() - buttonW) * 0.5f;
    l.rename = {leftX, middle - buttonH - 8.0f * s, buttonW, buttonH};
    l.turnOver = {leftX, middle + 8.0f * s, buttonW, buttonH};
    l.entrance = {rightX, middle - buttonH * 0.5f, buttonW, buttonH};

    const float pillH = 46.0f * s, pillY = l.bar.y + 20.0f * s;
    float x = edge;
    for (UiRect& r : l.parts) {
        r = {x, pillY, 164.0f * s, pillH};
        x = r.right() + 10.0f * s;
    }
    l.note = {x + 14.0f * s, l.bar.y + 14.0f * s, right - x - 14.0f * s, 58.0f * s};
    l.store = {right - 250.0f * s, pillY, 250.0f * s, pillH};
    for (int i = 0; i < items; ++i) l.strip.push_back(stripCard(i, kItem, s, scroll, l.bar.y + 84.0f * s, 158.0f * s));
    return l;
}

float cardMaxScroll(int items, float width, float scale) { return stripMax(items, kItem, width, scale); }
float cardScrollTo(int item, int items, float scroll, float width, float scale) { return stripTo(item, items, kItem, scroll, width, scale); }

bool chooseCardItem(const items::Holdings& holdings, card::Look& mine, CardChoice& c, int item) {
    c.item = std::clamp(item, 0, static_cast<int>(card::itemsOf(c.part).size()) - 1);
    int& used = mine[static_cast<std::size_t>(c.part)];
    if (used == c.item || !card::owned(holdings, c.part, c.item)) return false;
    used = c.item;
    return true;
}

void chooseCardPart(const items::Holdings& holdings, const card::Look& mine, CardChoice& c, card::Part part) {
    c = {part, card::usable(holdings, mine)[static_cast<std::size_t>(part)]};
}

card::Look cardShown(const items::Holdings& holdings, const card::Look& mine, const CardChoice& c) {
    card::Look look = card::usable(holdings, mine);
    look[static_cast<std::size_t>(c.part)] = c.item;
    return card::known(look);
}

CardItemView cardItem(const items::Holdings& holdings, const card::Look& mine, card::Part part, int item) {
    CardItemView v{};
    const items::Need& need = itemAt(part, item).need;
    v.name = card::itemName(part, item);
    v.how = items::howToGet(holdings, need, card::thing(part, item));
    if (need.how == items::How::Deed) v.rule = items::deedRule(static_cast<items::Deed>(need.value));
    v.sold = !v.how.empty() && (need.how == items::How::Chalk || need.how == items::How::Gold);
    v.inUse = card::usable(holdings, mine)[static_cast<std::size_t>(part)] == item;
    return v;
}


// Pages drawn for 1600x900, in the middle of any other window. Small windows have larger writing for their
// size, so there the page itself is made to fit.
EntranceLayout entranceLayout(float width, float height, float scale, bool twoCards) {
    EntranceLayout l{};
    const float s = std::min({scale, width / 1600.0f, height / 900.0f}), shape = 353.0f / 560.0f;
    const float x = 0.5f * (width - 1600.0f * s), y = 0.5f * (height - 900.0f * s);
    const auto at = [&](float px, float py, float w, float h) { return UiRect{x + px * s, y + py * s, w * s, h * s}; };
    if (twoCards) {
        l.mine = at(60.0f, 110.0f, 710.0f, 710.0f * shape);
        l.theirs = at(830.0f, 300.0f, 710.0f, 710.0f * shape);
        l.vs = at(830.0f, 130.0f, 710.0f, 110.0f);
        l.words = at(60.0f, 640.0f, 710.0f, 60.0f);
    } else {
        l.mine = at(90.0f, 170.0f, 800.0f, 800.0f * shape);
        l.vs = at(950.0f, 290.0f, 600.0f, 260.0f);
        l.words = at(90.0f, 760.0f, 1000.0f, 60.0f);
    }
    l.skip = {width - 44.0f * scale - 210.0f * scale, height - 32.0f * scale - 56.0f * scale, 210.0f * scale, 56.0f * scale};
    return l;
}

WinLayout winLayout(float width, float height, float scale, float panelWidth) {
    WinLayout l{};
    const float menu = 112.0f * scale; // Its button stands in the top right corner
    const float gap = 64.0f * scale, cardW = std::min(690.0f * scale, width - panelWidth - gap - 45.0f * scale - menu), cardH = cardW * 353.0f / 560.0f;
    const float left = std::min(0.5f * (width - cardW - gap - panelWidth), width - menu - panelWidth - gap - cardW);
    l.card = {left, 0.5f * (height - cardH), cardW, cardH};
    l.panelX = left + cardW + gap + 0.5f * panelWidth;
    return l;
}

} // namespace snooker::ui
