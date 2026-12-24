// The store: what is sold and for how much, who owns it, the purse, and what playing pays.
#include "app/app_settings.hpp"
#include "app/card/card_items.hpp"
#include "app/career/looks.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/items/ownership.hpp"
#include "app/settings_io.hpp"
#include "app/store/goods.hpp"
#include "app/text/language.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace snooker;
using namespace snooker::store;
using items::Bought;
using items::Holdings;
using items::How;
using items::Thing;
using items::word;

namespace {

const career::Progress kFresh{};

struct InEnglish {
    text::Language was = text::language();
    InEnglish() { text::setLanguage(text::Language::English); }
    ~InEnglish() { text::setLanguage(was); }
};

const Set& setOf(std::string_view id) {
    const auto it = std::find_if(sets().begin(), sets().end(), [&](const Set& s) { return s.id == id; });
    REQUIRE(it != sets().end());
    return *it;
}

int priceOfOne(const Thing& t) {
    const Good* g = find(word(t));
    REQUIRE(g != nullptr);
    return g->need.value;
}

} // namespace

TEST_CASE("Store: one list of everything there is", "[store]") {
    std::set<std::string> words;
    std::set<std::string> kinds;
    for (const Good& g : goods()) {
        const std::string w = word(g.thing);
        CAPTURE(w);
        CHECK(words.insert(w).second);
        CHECK(w.find_first_of(" ,=\n") == std::string::npos); // It goes into a file
        const Good* back = find(w);
        REQUIRE(back != nullptr);
        CHECK(word(back->thing) == w);
        kinds.emplace(g.thing.kind);
    }
    CHECK(kinds == std::set<std::string>{"cue", "frame", "background", "title", "ball", "entrance", "cloth"});
    CHECK(words.contains("cue:jade:jump"));
    CHECK(words.contains("frame:walnut"));
    CHECK(words.contains("cloth:midnight"));
    CHECK(find("cue:jade") == nullptr);
    CHECK(find("") == nullptr);
    CHECK(find("frame:nope") == nullptr);
}

TEST_CASE("Store: every price is one of the design's", "[store]") {
    int chalk = 0, all = 0, gold = 0;
    for (const Good& g : goods()) {
        CAPTURE(word(g.thing));
        const bool cue = g.thing.kind == "cue";
        if (!cue || g.thing.type == "play") ++all; // A style as one
        if (g.need.how == How::Gold) {
            CHECK(g.need.value == 20);
            CHECK(g.thing.kind != "title"); // Never for money
            if (!cue || g.thing.type == "play") ++gold;
        }
        if (g.need.how != How::Chalk) continue;
        const int p = g.need.value;
        if (cue) CHECK(p == 200);
        else if (g.thing.kind == "title") CHECK((p == 100 || p == 150));
        else if (g.thing.kind == "cloth") CHECK(p == 300);
        else CHECK((p >= 150 && p <= 400));
        if (!cue) chalk += p;
        else if (g.thing.type == "play") chalk += 600;
    }
    CHECK(chalk == 7100);
    CHECK(gold == 13);
    CHECK(gold * 5 <= all); // At least four in five need no money
}

TEST_CASE("Store: who owns what was bought", "[store]") {
    const InEnglish english;
    Bought bought;
    CHECK(bought.add("cue:jade:jump"));
    CHECK_FALSE(bought.add("cue:jade:jump")); // Once is enough
    CHECK(bought.add("frame:walnut"));
    CHECK(bought.add("cue:ember:play")); // For Golden Eights: not from this list
    CHECK(bought.words().size() == 3);
    const Holdings mine{kFresh, 0, &bought};
    const int jade = cues::styleIndex("jade"), ember = cues::styleIndex("ember");
    CHECK(cues::owned(mine, jade, cues::Type::Jump));
    CHECK_FALSE(cues::owned(mine, jade, cues::Type::Play));
    CHECK_FALSE(cues::owned({kFresh}, jade, cues::Type::Jump));
    CHECK_FALSE(cues::owned(mine, ember, cues::Type::Play));
    CHECK(cues::usable(mine, {jade, jade, jade, ember}) == cues::CueSet{0, 0, jade, 0});
    CHECK(card::owned(mine, card::Part::Frame, card::itemIndex(card::Part::Frame, "walnut")));
    CHECK_FALSE(card::owned(mine, card::Part::Frame, card::itemIndex(card::Part::Frame, "rail")));
    CHECK(card::usable(mine, {card::itemIndex(card::Part::Frame, "walnut"), 0, 0, 0, 0})[0] != 0);

    const Holdings steam{kFresh, 0, nullptr, &bought};
    CHECK(cues::owned(steam, ember, cues::Type::Play));
    CHECK_FALSE(cues::owned(steam, jade, cues::Type::Jump)); // Chalk's is the other list

    CHECK(cues::howToGet(mine, jade, cues::Type::Jump).empty());
    CHECK(cues::howToGet(mine, jade, cues::Type::Play) == "200 Chalk");
    CHECK(cues::howToGet(mine, ember, cues::Type::Play) == "20 Golden Eights");
}

TEST_CASE("Store: the sets of the design", "[store]") {
    struct Row {
        std::string_view id;
        How coin;
        int price, apart;
        std::size_t parts;
    };
    for (const Row& r : {Row{"regular", How::Chalk, 1100, 1450, 7}, {"porcelain", How::Gold, 80, 100, 6}, {"neon", How::Gold, 100, 120, 7},
                         {"lanterns", How::Gold, 80, 100, 6}, {"ember", How::Gold, 60, 80, 4}, {"voltage", How::Gold, 60, 80, 4}}) {
        CAPTURE(r.id);
        const Set& s = setOf(r.id);
        CHECK(s.offer.coin == r.coin);
        CHECK(s.offer.price == r.price);
        CHECK(s.offer.parts.size() == r.parts);
        CHECK(priceOf({kFresh}, s.offer) == r.price);
        CHECK(oneByOne({kFresh}, s.offer) == r.apart); // The cues as all four
        for (const Thing& t : s.offer.parts) {
            const Good* g = find(word(t));
            REQUIRE(g != nullptr);
            CHECK(g->need.how == r.coin);
        }
    }
    CHECK(sets().size() == 6);
    CHECK(allFour(cues::styleIndex("jade")).price == 600);
    CHECK(allFour(cues::styleIndex("ember")).price == 60);
    CHECK(allFour(cues::styleIndex("crown")).parts.empty()); // Won, not sold
    CHECK(allFour(0).parts.empty());
    CHECK(cents(20) == 99);
    CHECK(cents(80) == 396);
}

TEST_CASE("Store: a set costs a share of what is missing", "[store]") {
    std::vector<Offer> offers;
    for (const Set& s : sets()) offers.push_back(s.offer);
    for (int i = 0; i < cues::kStyles; ++i)
        if (!allFour(i).parts.empty()) offers.push_back(allFour(i));
    CHECK(offers.size() == 6 + 9);
    for (const Offer& o : offers) {
        const int step = o.coin == How::Gold ? 20 : 10;
        for (unsigned mix = 0; mix < 1u << o.parts.size(); ++mix) { // Every mix of owned parts
            Bought b;
            int others = 0, left = 0, cueMoney = 0;
            for (std::size_t i = 0; i < o.parts.size(); ++i) {
                if (mix >> i & 1u) {
                    b.add(word(o.parts[i]));
                    continue;
                }
                ++left;
                (o.parts[i].kind == "cue" ? cueMoney : others) += priceOfOne(o.parts[i]);
            }
            const Holdings mine{kFresh, 0, &b, &b};
            const int price = priceOf(mine, o);
            CAPTURE(word(o.parts[0]), mix, price);
            CHECK(missing(mine, o).size() == static_cast<std::size_t>(left));
            CHECK(price % step == 0);
            CHECK(price <= others + cueMoney);
            if (o.parts.size() > 4) CHECK(oneByOne(mine, o) == others + priceOf(mine, allFour(cues::styleIndex(o.parts[0].id))));
            else CHECK(oneByOne(mine, o) == cueMoney);
            CHECK(price <= oneByOne(mine, o));
            if (left == 0) CHECK(price == 0);
            else CHECK(price >= step);
            if (left == 1) CHECK(price == others + cueMoney); // The last one has one price wherever it is bought
            if (left == static_cast<int>(o.parts.size())) CHECK(price == o.price);
        }
    }
}

TEST_CASE("Store: the cloths, by word in the settings", "[store][looks]") {
    using namespace career;
    std::set<std::string> ids;
    std::map<How, int> had;
    for (int i = 0; i < kLooks; ++i) {
        const ClothLook& c = cloths()[static_cast<std::size_t>(i)];
        ids.emplace(c.id);
        ++had[c.need.how];
        CHECK(lookIndex(c.id) == i);
        CHECK(c.eight == (c.id == "midnight"));
        CHECK(lookUnlocked({kFresh}, i) == (i == 0));
        app::AppSettings s;
        s.cloth = i;
        CHECK(app::parseSettings(app::serializeSettings(s)).cloth == i);
    }
    CHECK(ids.size() == static_cast<std::size_t>(kLooks));
    CHECK(kLooks == 9);
    CHECK(had == std::map<How, int>{{How::Free, 1}, {How::Boss, 4}, {How::Chalk, 3}, {How::Gold, 1}});
    CHECK(lookIndex("nope") == 0);

    CHECK(app::parseSettings("[looks]\ncloth=2\n").cloth == 2); // From before there was a store
    CHECK(app::parseSettings("[looks]\ncloth=7\n").cloth == 0);
    CHECK(app::parseSettings("[looks]\ncloth=velvet\n").cloth == 0);
    CHECK(app::serializeSettings({}).find("cloth=green\n") != std::string::npos);

    Bought b;
    const int olive = lookIndex("olive");
    CHECK(usableLook({kFresh, 0, &b}, olive) == 0);
    b.add("cloth:olive");
    CHECK(usableLook({kFresh, 0, &b}, olive) == olive);
    CHECK(usableLook({kFresh, 0, &b}, lookIndex("midnight")) == 0);
}
