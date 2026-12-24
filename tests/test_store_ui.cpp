// The Store screen: what it says, where everything goes, and its small window.
#include "app/launch_options.hpp"
#include "app/store/goods.hpp"
#include "app/store/purse.hpp"
#include "app/text/language.hpp"
#include "app/ui/store_model.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

using namespace snooker;
using namespace snooker::ui;
using items::Bought;
using items::Holdings;
using items::How;

namespace {

const career::Progress kFresh{};

struct InEnglish {
    text::Language was = text::language();
    InEnglish() { text::setLanguage(text::Language::English); }
    ~InEnglish() { text::setLanguage(was); }
};

int partsOf(StoreTab t) { return t == StoreTab::Cues ? cues::kTypes : t == StoreTab::Card ? card::kParts : 1; }

StoreChoice at(StoreTab tab, int part, int number) {
    const auto c = storeAt(tab, part, number);
    REQUIRE(c);
    return *c;
}
StoreChoice cue(const char* id, cues::Type t = cues::Type::Play) { return at(StoreTab::Cues, static_cast<int>(t), cues::styleIndex(id)); }
StoreChoice onCard(card::Part p, const char* id) { return at(StoreTab::Card, static_cast<int>(p), card::itemIndex(p, id)); }
StoreChoice cloth(const char* id) { return at(StoreTab::Tables, 0, career::lookIndex(id)); }
StoreChoice set(int n) { return at(StoreTab::Sets, 0, n); }

bool apart(const UiRect& a, const UiRect& b) {
    return a.right() <= b.x + 0.01f || b.right() <= a.x + 0.01f || a.bottom() <= b.y + 0.01f || b.bottom() <= a.y + 0.01f;
}

} // namespace

TEST_CASE("Store: everything there is to have is in one strip, in order", "[store][ui]") {
    std::multiset<std::string> seen;
    for (int t = 0; t < kStoreTabs; ++t)
        for (int part = 0; part < partsOf(static_cast<StoreTab>(t)); ++part) {
            const auto tab = static_cast<StoreTab>(t);
            const std::vector<int> strip = storeStrip(tab, part);
            CAPTURE(t, part);
            REQUIRE_FALSE(strip.empty());
            int last = 0;
            for (int i = 0; i < static_cast<int>(strip.size()); ++i) {
                const StoreChoice c{tab, part, i};
                CHECK(storeAt(tab, part, strip[static_cast<std::size_t>(i)]) == c);
                if (tab == StoreTab::Sets) continue;
                const store::Good* g = store::find(items::word(storeThing(c)));
                REQUIRE(g);
                seen.insert(items::word(g->thing));
                const int order = g->need.how == How::Chalk ? 0 : g->need.how == How::Gold ? 1 : 2;
                CHECK(g->need.how != How::Free);
                CHECK(order >= last);
                last = order;
            }
        }
    for (const store::Good& g : store::goods()) {
        CAPTURE(items::word(g.thing));
        CHECK(seen.count(items::word(g.thing)) == (g.need.how == How::Free ? 0u : 1u));
    }
    CHECK(storeStrip(StoreTab::Sets, 0).size() == store::sets().size());
    CHECK_FALSE(storeAt(StoreTab::Cues, 0, 0)); // The house cue is not in the store
}

TEST_CASE("Store: what it says of an item", "[store][ui]") {
    const InEnglish en;
    app::AppSettings used{};
    Bought b;
    const Holdings mine{kFresh, 0, &b};
    const auto see = [&](const StoreChoice& c) { return storeView(mine, used, c); };

    StoreView v = see(cue("jade", cues::Type::Break));
    CHECK((v.name == "Jade" && v.line == "Break cue"));
    CHECK((!v.premium && !v.owned && !v.inUse && v.how.empty() && v.money.empty()));
    CHECK((v.coin == How::Chalk && v.price == 200));
    CHECK(v.all.price == 600);
    CHECK(v.use == "Use this cue");
    b.add("cue:jade:break");
    v = see(cue("jade", cues::Type::Break));
    CHECK((v.owned && !v.inUse && v.price == 0));
    CHECK(v.all.price == 450);
    used.cues[1] = cues::styleIndex("jade");
    CHECK(see(cue("jade", cues::Type::Break)).inUse);
    b.add("cue:jade:play");
    b.add("cue:jade:jump");
    CHECK(see(cue("jade")).all.price == 200);
    CHECK(see(cue("jade", cues::Type::Snooker)).all.parts.empty()); // The same as the one on show
    b.add("cue:jade:snooker");
    v = see(cue("jade"));
    CHECK((v.all.parts.empty() && v.canAll));

    v = see(cue("ember"));
    CHECK((v.premium && !v.owned && v.coin == How::Gold && v.price == 20 && v.money == "$0.99"));
    CHECK((v.all.price == 60 && v.all.coin == How::Gold));
    v = see(cue("crown"));
    CHECK((v.price == 0 && !v.owned && !v.how.empty() && v.all.parts.empty() && !v.canAll));

    v = see(onCard(card::Part::Background, "city"));
    CHECK((v.name == "City at night" && v.line == "Card background" && v.premium && v.price == 20));
    v = see(onCard(card::Part::Title, "nightowl"));
    CHECK((v.line == "Card title" && v.price == 100));
    v = see(onCard(card::Part::Title, "century"));
    CHECK((v.price == 0 && v.line == items::deedRule(items::Deed::Century)));
    b.add("frame:walnut");
    v = see(onCard(card::Part::Frame, "walnut"));
    CHECK((v.owned && !v.inUse && v.use == "Put on my card"));

    v = see(cloth("olive"));
    CHECK((v.name == "Olive" && v.price == 300 && v.line == "Table cloth. All cloths play the same."));
    CHECK(see(cloth("midnight")).money == "$0.99");
    CHECK(see(cloth("wine")).how == see(cloth("wine")).how);
    CHECK_FALSE(see(cloth("wine")).how.empty());
}

TEST_CASE("Store: what it says of a set", "[store][ui]") {
    const InEnglish en;
    app::AppSettings used{};
    Bought b, golden;
    const Holdings mine{kFresh, 0, &b, &golden};
    StoreView v = storeView(mine, used, set(0));
    CHECK((v.name == "Club regular" && v.price == 1100 && v.note == "1,450 one by one"));
    CHECK(v.line == "Four cues  ·  Frame  ·  Background  ·  Entrance");
    CHECK((v.all.parts.empty() && !v.canAll)); // Its button is the big one
    b.add("frame:walnut");
    CHECK(storeView(mine, used, set(0)).note.find("What you own comes off the price") != std::string::npos);
    v = storeView(mine, used, set(1));
    CHECK((v.premium && v.price == 80 && v.money == "$3.96" && v.note == "100 one by one"));
    for (const items::Thing& t : store::sets()[1].offer.parts) golden.add(items::word(t));
    v = storeView(mine, used, set(1));
    CHECK((v.owned && !v.inUse && v.price == 0 && v.note.empty() && v.use == "Use the whole set"));
    useGood(mine, used, set(1));
    CHECK(storeView(mine, used, set(1)).inUse);
    CHECK(used.cues == cues::CueSet{cues::styleIndex("porcelain"), cues::styleIndex("porcelain"), cues::styleIndex("porcelain"), cues::styleIndex("porcelain")});
    CHECK(used.card[0] == card::itemIndex(card::Part::Frame, "porcelain"));
    CHECK(used.card[1] == 0); // Not in the set
}

TEST_CASE("Store: using what is owned, and only that", "[store][ui]") {
    app::AppSettings used{};
    Bought b;
    const Holdings mine{kFresh, 0, &b};
    for (const StoreChoice& c : {cue("jade"), onCard(card::Part::Ball, "moon"), cloth("sand"), set(0), cloth("midnight")}) useGood(mine, used, c);
    CHECK((used.cues == cues::CueSet{} && used.card == card::Look{} && used.cloth == 0));
    for (const char* w : {"cue:jade:play", "ball:moon", "cloth:sand"}) b.add(w);
    for (const StoreChoice& c : {cue("jade"), onCard(card::Part::Ball, "moon"), cloth("sand")}) {
        useGood(mine, used, c);
        CHECK(storeView(mine, used, c).inUse);
    }
    CHECK(used.cues == cues::CueSet{cues::styleIndex("jade"), 0, 0, 0});
    CHECK(used.cloth == career::lookIndex("sand"));
    CHECK(used.card[3] == card::itemIndex(card::Part::Ball, "moon"));
}

TEST_CASE("Store: the small window", "[store][ui]") {
    const InEnglish en;
    Bought b;
    const Holdings mine{kFresh, 0, &b};
    const StoreChoice jade = cue("jade");
    AskView a = askView(mine, 2450, storeAsk(jade, false));
    CHECK((a.title == "Jade" && a.what == "Playing cue" && a.enough));
    CHECK((a.price == 200 && a.have == 2450 && a.rest == 2250 && a.advice.empty()));
    a = askView(mine, 200, storeAsk(jade, false));
    CHECK((a.enough && a.rest == 0));
    a = askView(mine, 450, storeAsk(jade, true));
    CHECK((a.title == "Jade" && a.what == "All four cues" && !a.enough && a.price == 600 && a.rest == 150));
    CHECK(a.advice == "Racks against AI Pro and frames of snooker pay the most Chalk.");
    CHECK(a.advice.find("Golden") == std::string::npos);
    CHECK(askView(mine, 5000, storeAsk(set(0), false)).what == "Four cues  ·  Frame  ·  Background  ·  Entrance");
    CHECK(thousands(0) == "0");
    CHECK(thousands(999) == "999");
    CHECK(thousands(2450) == "2,450");
    CHECK(thousands(999999999) == "999,999,999");
}

TEST_CASE("Store: every piece has its place", "[store][ui]") {
    const std::pair<float, float> sizes[] = {{1024.0f, 576.0f}, {1280.0f, 720.0f}, {1280.0f, 1024.0f}, {1600.0f, 900.0f}, {1920.0f, 1080.0f}, {2560.0f, 1080.0f}, {3840.0f, 1080.0f}, {3840.0f, 2160.0f}};
    for (const auto& [w, h] : sizes)
        for (int t = 0; t < kStoreTabs; ++t) {
            CAPTURE(w, h, t);
            const float s = uiScale(w, h);
            const auto tab = static_cast<StoreTab>(t);
            const int cards = static_cast<int>(storeStrip(tab, 0).size());
            const StoreLayout l = storeLayout(w, h, s, tab, cards, 0.0f);
            const auto inside = [&](const UiRect& r) { return r.w > 0.0f && r.h > 0.0f && r.x >= 0.0f && r.y >= 0.0f && r.right() <= w + 0.01f && r.bottom() <= h + 0.01f; };
            std::vector<UiRect> pieces{l.title, l.chalk, l.home, l.name, l.prev, l.next, l.look, l.buy, l.under, l.all};
            pieces.insert(pieces.end(), l.tabs.begin(), l.tabs.end());
            pieces.insert(pieces.end(), l.parts.begin(), l.parts.end());
            CHECK(l.parts.size() == static_cast<std::size_t>(tab == StoreTab::Cues || tab == StoreTab::Card ? partsOf(tab) : 0));
            for (std::size_t i = 0; i < pieces.size(); ++i) {
                CAPTURE(i);
                CHECK(inside(pieces[i]));
                for (std::size_t k = 0; k < i; ++k) CHECK(apart(pieces[i], pieces[k]));
            }
            CHECK(l.stage.h > h * 0.55f);
            CHECK(inside(l.card));
            for (const UiRect& r : {l.buy, l.look, l.home, l.chalk, l.next}) CHECK(apart(l.card, r));
            for (const UiRect& r : l.cues) {
                CHECK(inside(r));
                CHECK(apart(r, l.look));
                CHECK(apart(r, l.name));
                CHECK(r.bottom() <= l.stage.bottom());
            }
            REQUIRE(l.strip.size() == static_cast<std::size_t>(cards));
            for (std::size_t i = 0; i < l.strip.size(); ++i) {
                CHECK((l.strip[i].y >= l.bar.y && l.strip[i].bottom() <= h));
                for (const UiRect& r : l.parts) CHECK(apart(l.strip[i], r));
                CHECK(apart(l.strip[i], l.all));
            }
            for (int i = 0; i < cards; ++i) {
                const float to = storeScrollTo(i, cards, 0.0f, w, s);
                const UiRect r = storeLayout(w, h, s, tab, cards, to).strip[static_cast<std::size_t>(i)];
                CHECK((r.x >= 0.0f && r.right() <= w));
            }
        }
}

TEST_CASE("Store: going through it", "[store][ui]") {
    StoreChoice c{};
    stepStoreItem(c, -1);
    CHECK(c == StoreChoice{});
    stepStoreItem(c, 1);
    CHECK(c.item == 1);
    stepStorePart(c, 1);
    CHECK(c == StoreChoice{StoreTab::Cues, 1, 1}); // The same style as a break cue
    stepStorePart(c, -5);
    CHECK(c.part == 0);
    stepStoreTab(c, 1);
    CHECK(c == StoreChoice{StoreTab::Card, 0, 0});
    stepStoreItem(c, 99);
    CHECK(c.item == static_cast<int>(storeStrip(StoreTab::Card, 0).size()) - 1);
    stepStorePart(c, 1);
    CHECK(c == StoreChoice{StoreTab::Card, 1, 0}); // Other things: from the start
    stepStoreTab(c, 1);
    stepStorePart(c, 1);
    CHECK(c == StoreChoice{StoreTab::Tables, 0, 0});
    stepStoreTab(c, 1);
    stepStoreTab(c, 1);
    CHECK(c.tab == StoreTab::Cues); // Round and round
    stepStoreTab(c, -1);
    CHECK(c.tab == StoreTab::Sets);
}

TEST_CASE("Store: pictures of it", "[store][ui]") {
    for (const char* v : {"store", "store_gold", "store_card", "store_tables", "store_sets", "store_ask", "store_short"}) {
        const char* args[] = {"3d-pool", "--overlay", v};
        app::LaunchOptions o{};
        CAPTURE(v);
        CHECK(app::parseLaunchOptions(3, const_cast<char**>(args), o).empty());
    }
}
