#include "app/ui/store_model.hpp"

#include "app/text/strings.hpp"
#include "app/ui/cues_model.hpp"

#include <algorithm>

namespace snooker::ui {

using items::How;
using text::tr;
using text::trf;

namespace {

constexpr float kEdge = 44.0f, kCard = 242.0f; // At scale 1

const items::Need& needOf(StoreTab tab, int part, int number) {
    const auto n = static_cast<std::size_t>(number);
    if (tab == StoreTab::Card) return card::itemsOf(static_cast<card::Part>(part))[n].need;
    if (tab == StoreTab::Tables) return career::cloths()[n].need;
    return cues::styles()[n].need;
}

const store::Set& setAt(const StoreChoice& c) { return store::sets()[static_cast<std::size_t>(storeNumber(c))]; }

std::string contents(const store::Offer& o) { // "Four cues  ·  Frame"
    std::string line = tr("Four cues");
    for (const items::Thing& t : o.parts)
        for (int p = 0; p < card::kParts; ++p)
            if (card::thing(static_cast<card::Part>(p), 0).kind == t.kind) line += std::string("  ·  ") + card::partName(static_cast<card::Part>(p));
    return line;
}

const char* cardLine(card::Part p) {
    switch (p) {
        case card::Part::Frame: return tr("Card frame");
        case card::Part::Background: return tr("Card background");
        case card::Part::Title: return tr("Card title");
        case card::Part::Ball: return tr("Ball on the card");
        case card::Part::Entrance: return tr("Card entrance");
    }
    return "";
}

void priced(StoreView& v, const items::Holdings& mine, const store::Offer& o) {
    if (o.parts.empty()) return;
    v.coin = o.coin;
    v.premium = o.coin == How::Gold;
    v.price = store::priceOf(mine, o);
    if (v.premium && v.price > 0) v.money = dollars(v.price);
}

} // namespace

std::string dollars(int golden) {
    const int c = store::cents(golden);
    return "$" + std::to_string(c / 100) + "." + (c % 100 < 10 ? "0" : "") + std::to_string(c % 100);
}

const char* storeTabName(StoreTab tab) {
    switch (tab) {
        case StoreTab::Cues: return tr("Cues");
        case StoreTab::Card: return tr("Player card");
        case StoreTab::Tables: return tr("Tables");
        case StoreTab::Sets: return tr("Sets");
    }
    return "";
}

int storeParts(StoreTab tab) { return tab == StoreTab::Cues ? cues::kTypes : tab == StoreTab::Card ? card::kParts : 0; }

std::vector<int> storeStrip(StoreTab tab, int part) {
    std::vector<int> strip;
    if (tab == StoreTab::Sets) {
        for (int i = 0; i < static_cast<int>(store::sets().size()); ++i) strip.push_back(i);
        return strip;
    }
    const int n = tab == StoreTab::Card ? static_cast<int>(card::itemsOf(static_cast<card::Part>(part)).size()) : tab == StoreTab::Tables ? career::kLooks : cues::kStyles;
    for (const int group : {0, 1, 2})
        for (int i = 0; i < n; ++i) {
            const How how = needOf(tab, part, i).how;
            if (how != How::Free && (how == How::Chalk ? 0 : how == How::Gold ? 1 : 2) == group) strip.push_back(i);
        }
    return strip;
}

std::optional<StoreChoice> storeAt(StoreTab tab, int part, int number) {
    const std::vector<int> strip = storeStrip(tab, part);
    const auto it = std::find(strip.begin(), strip.end(), number);
    if (it == strip.end()) return std::nullopt;
    return StoreChoice{tab, part, static_cast<int>(it - strip.begin())};
}

int storeNumber(const StoreChoice& c) { return storeStrip(c.tab, c.part)[static_cast<std::size_t>(c.item)]; }

items::Thing storeThing(const StoreChoice& c) {
    const int n = storeNumber(c);
    if (c.tab == StoreTab::Card) return card::thing(static_cast<card::Part>(c.part), n);
    if (c.tab == StoreTab::Tables) return career::clothThing(n);
    return cues::thing(n, static_cast<cues::Type>(c.part));
}

void stepStoreItem(StoreChoice& c, int by) { c.item = std::clamp(c.item + by, 0, static_cast<int>(storeStrip(c.tab, c.part).size()) - 1); }

void stepStorePart(StoreChoice& c, int by) {
    const int to = std::clamp(c.part + by, 0, std::max(0, storeParts(c.tab) - 1));
    if (to == c.part) return;
    c.part = to;
    if (c.tab != StoreTab::Cues) c.item = 0;
}

void stepStoreTab(StoreChoice& c, int by) {
    c = {static_cast<StoreTab>(((static_cast<int>(c.tab) + by) % kStoreTabs + kStoreTabs) % kStoreTabs), 0, 0};
}

StoreView storeView(const items::Holdings& mine, const app::AppSettings& used, const StoreChoice& c) {
    StoreView v{};
    const int n = storeNumber(c);
    if (c.tab == StoreTab::Sets) {
        const store::Set& s = setAt(c);
        const std::size_t left = store::missing(mine, s.offer).size();
        v.name = tr(s.name);
        v.line = contents(s.offer);
        v.use = tr("Use the whole set");
        v.owned = left == 0;
        priced(v, mine, s.offer);
        if (!v.owned) {
            v.note = trf("{0} one by one", {thousands(store::oneByOne(mine, s.offer))});
            if (left < s.offer.parts.size()) v.note += std::string("  ·  ") + tr("What you own comes off the price");
        }
        app::AppSettings then = used;
        useGood(mine, then, c);
        v.inUse = v.owned && cues::usable(mine, then.cues) == cues::usable(mine, used.cues) && card::usable(mine, then.card) == card::usable(mine, used.card);
        return v;
    }
    const items::Thing thing = storeThing(c);
    const items::Need& need = needOf(c.tab, c.part, n);
    v.owned = items::has(mine, need, thing);
    if (need.how != How::Chalk && need.how != How::Gold) v.how = items::howToGet(mine, need, thing);
    priced(v, mine, store::one(thing));
    if (c.tab == StoreTab::Card) {
        const auto part = static_cast<card::Part>(c.part);
        v.name = card::itemName(part, n);
        v.line = need.how == How::Deed ? items::deedRule(static_cast<items::Deed>(need.value)) : cardLine(part);
        v.use = tr("Put on my card");
        v.inUse = card::usable(mine, used.card)[static_cast<std::size_t>(part)] == n;
    } else if (c.tab == StoreTab::Tables) {
        v.name = tr(career::cloths()[static_cast<std::size_t>(n)].name);
        v.line = tr("Table cloth. All cloths play the same.");
        v.use = tr("Use this cloth");
        v.inUse = career::usableLook(mine, used.cloth) == n;
    } else {
        const CuesView cue = cuesView(mine, used.cues, {n, static_cast<cues::Type>(c.part)});
        v.name = cue.name;
        v.line = cue.type;
        v.family = cue.family;
        v.use = tr("Use this cue");
        v.inUse = cue.inUse;
        v.canAll = cue.canAll;
        store::Offer all = store::allFour(n);
        const std::vector<items::Thing> left = store::missing(mine, all);
        if (left.size() > 1 || (left.size() == 1 && v.owned)) {
            all.price = store::priceOf(mine, all);
            v.all = std::move(all);
        }
    }
    return v;
}

void useGood(const items::Holdings& mine, app::AppSettings& used, const StoreChoice& c) {
    const int n = storeNumber(c);
    if (c.tab == StoreTab::Sets) {
        const store::Set& s = setAt(c);
        used.cues = useAllFour(mine, used.cues, s.style);
        for (const items::Thing& t : s.offer.parts)
            for (int p = 0; p < card::kParts; ++p) {
                const auto part = static_cast<card::Part>(p);
                const int item = card::itemIndex(part, t.id);
                if (card::thing(part, 0).kind == t.kind && card::owned(mine, part, item)) used.card[static_cast<std::size_t>(p)] = item;
            }
        return;
    }
    if (!items::has(mine, needOf(c.tab, c.part, n), storeThing(c))) return;
    if (c.tab == StoreTab::Card) used.card[static_cast<std::size_t>(c.part)] = n;
    else if (c.tab == StoreTab::Tables) used.cloth = n;
    else used.cues[static_cast<std::size_t>(c.part)] = n;
}

StoreAsk storeAsk(const StoreChoice& c, bool all) { return {c, all}; }

store::Offer offerOf(const StoreAsk& ask) {
    if (ask.item.tab == StoreTab::Sets) return setAt(ask.item).offer;
    return ask.all ? store::allFour(storeNumber(ask.item)) : store::one(storeThing(ask.item));
}

AskView askView(const items::Holdings& mine, int chalk, const StoreAsk& ask) {
    AskView a{};
    const StoreView v = storeView(mine, app::AppSettings{}, ask.item);
    a.title = v.name;
    a.what = ask.all ? std::string(tr("All four cues")) : v.line;
    a.price = store::priceOf(mine, offerOf(ask));
    a.have = chalk;
    a.enough = chalk >= a.price;
    a.rest = a.enough ? chalk - a.price : a.price - chalk;
    if (!a.enough) a.advice = tr("Racks against AI Pro and frames of snooker pay the most Chalk.");
    return a;
}

std::string thousands(int n) {
    std::string s = std::to_string(n);
    for (int at = static_cast<int>(s.size()) - 3; at > 0; at -= 3) s.insert(static_cast<std::size_t>(at), 1, ',');
    return s;
}

float storeMaxScroll(int cards, float width, float scale) { return stripMax(cards, kCard, width, scale); }
float storeScrollTo(int card, int cards, float scroll, float width, float scale) { return stripTo(card, cards, kCard, scroll, width, scale); }

StoreLayout storeLayout(float width, float height, float scale, StoreTab tab, int cards, float scroll) {
    StoreLayout l{};
    const float s = scale, edge = kEdge * s, right = width - edge;
    const float barH = 262.0f * s;
    l.bar = {0.0f, height - barH, width, barH};
    l.stage = {0.0f, 0.0f, width, l.bar.y};

    const float topY = 34.0f * s, topH = 50.0f * s;
    l.title = {edge, topY, 180.0f * s, topH};
    float x = l.title.right() + 34.0f * s;
    for (UiRect& r : l.tabs) {
        r = {x, topY, 152.0f * s, topH};
        x = r.right() + 10.0f * s;
    }
    l.home = {right - 140.0f * s, topY, 140.0f * s, topH};
    l.chalk = {l.home.x - 44.0f * s - 190.0f * s, topY, 190.0f * s, topH};

    const float arrow = 58.0f * s, middle = l.stage.h * 0.5f - arrow * 0.5f;
    l.prev = {24.0f * s, middle, arrow, arrow};
    l.next = {width - 24.0f * s - arrow, middle, arrow, arrow};
    const float inner = l.prev.right() + 30.0f * s;
    l.name = {inner, 118.0f * s, std::min(width * (tab == StoreTab::Card || tab == StoreTab::Sets ? 0.44f : 0.6f), 900.0f * s), 90.0f * s};

    const float buttonH = 72.0f * s, underH = 30.0f * s, y = l.stage.bottom() - 14.0f * s - underH - 6.0f * s - buttonH;
    l.buy = {right - 330.0f * s, y, 330.0f * s, buttonH};
    l.under = {l.buy.x, l.buy.bottom() + 6.0f * s, l.buy.w, underH};
    l.look = {l.buy.x - 14.0f * s - 290.0f * s, y, 290.0f * s, buttonH};

    // The card fills what is left on the right above the buttons
    const float cardTop = topY + topH + 26.0f * s, cardBottom = l.buy.y - 18.0f * s, shape = 560.0f / 353.0f;
    const float cardRight = l.next.x - 22.0f * s, cardLeft = l.name.right() + 14.0f * s;
    const float cardW = std::min((cardBottom - cardTop) * shape, cardRight - cardLeft), cardH = cardW / shape;
    l.card = {cardRight - cardW, cardTop + 0.5f * (cardBottom - cardTop - cardH), cardW, cardH};

    const float cueTop = l.name.bottom() + 100.0f * s, cueRight = std::min(l.look.x, l.card.x) - 26.0f * s, each = (l.stage.bottom() - 16.0f * s - cueTop) / static_cast<float>(cues::kTypes);
    for (int i = 0; i < cues::kTypes; ++i) l.cues[static_cast<std::size_t>(i)] = {inner, cueTop + each * static_cast<float>(i), std::max(1.0f, cueRight - inner), each};

    const float pillH = 46.0f * s, pillY = l.bar.y + 18.0f * s, pillW = (tab == StoreTab::Card ? 164.0f : 158.0f) * s;
    x = edge;
    for (int i = 0; i < storeParts(tab); ++i) {
        l.parts.push_back({x, pillY, pillW, pillH});
        x += pillW + 10.0f * s;
    }
    l.all = {right - 380.0f * s, pillY, 380.0f * s, pillH};
    for (int i = 0; i < cards; ++i) l.strip.push_back(stripCard(i, kCard, s, scroll, l.bar.y + 82.0f * s, 160.0f * s));
    return l;
}

} // namespace snooker::ui
