// The store: what is sold and for how much, who owns it, the purse, and what playing pays.
#include "app/app_settings.hpp"
#include "app/card/card_items.hpp"
#include "app/career/looks.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/items/ownership.hpp"
#include "app/settings_io.hpp"
#include "app/moments/saved_match.hpp"
#include "app/store/goods.hpp"
#include "app/store/pay.hpp"
#include "app/store/purse.hpp"
#include "app/text/language.hpp"
#include "app/launch_options.hpp"
#include "app/ui/moments_model.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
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

struct Folder { // Of its own, gone afterwards
    std::filesystem::path at;
    explicit Folder(const char* name) : at(std::filesystem::temp_directory_path() / name) { std::filesystem::remove_all(at); }
    ~Folder() { std::filesystem::remove_all(at); }
};

MatchConfig against(AIDifficulty level, GameRulesetType game = GameRulesetType::Heyball) {
    MatchConfig c{};
    c.ruleset = game;
    c.playMode = PlayMode::VsAI;
    c.aiDifficulty = level;
    return c;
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
    CHECK(chalk == 9500);
    CHECK(gold == 22);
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
    CHECK(offers.size() == 6 + 15);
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

TEST_CASE("Chalk: what a rack pays", "[store][chalk]") {
    const auto pay = [](MatchConfig c, bool won, bool friendly = false) {
        return payFor({.match = c, .online = friendly, .won = won, .balls = 12}).sum();
    };
    const GameRulesetType snooker = GameRulesetType::Snooker;
    CHECK(pay(against(AIDifficulty::Easy), false) == 10);
    CHECK(pay(against(AIDifficulty::Easy), true) == 20);
    CHECK(pay(against(AIDifficulty::Medium), false) == 15);
    CHECK(pay(against(AIDifficulty::Medium), true) == 30);
    CHECK(pay(against(AIDifficulty::Pro), false) == 20);
    CHECK(pay(against(AIDifficulty::Pro), true) == 40);
    CHECK(pay(against(AIDifficulty::Pro, GameRulesetType::NineBall), true) == 40);
    CHECK(pay(against(AIDifficulty::Easy, snooker), false) == 30);
    CHECK(pay(against(AIDifficulty::Medium, snooker), true) == 90);
    CHECK(pay(against(AIDifficulty::Pro, snooker), true) == 120);
    MatchConfig rival = against(AIDifficulty::Pro);
    rival.aiPersona.emplace(); // The career pays the same against everyone
    CHECK(pay(rival, true) == 30);
    MatchConfig two = against(AIDifficulty::Pro);
    two.playMode = PlayMode::Local2Player;
    CHECK(pay(two, true) == 0);        // Two at one PC
    CHECK(pay(two, true, true) == 30); // A friend online
    CHECK(pay(two, false, true) == 15);
    two.playMode = PlayMode::FreePractice;
    CHECK(pay(two, true) == 0);
    CHECK(2 * pay(against(AIDifficulty::Medium), true) + pay(against(AIDifficulty::Medium), false) == 75);

    const RackPay full = payFor({.match = against(AIDifficulty::Medium), .won = true, .cleared = true});
    CHECK((full.rack == 30 && full.clearance == 25 && full.bigBreak == 0));
    CHECK(payFor({.match = against(AIDifficulty::Medium, snooker), .won = false, .highBreak = 49, .balls = 12}).sum() == 45);
    CHECK(payFor({.match = against(AIDifficulty::Medium, snooker), .won = false, .highBreak = 50, .balls = 12}).sum() == 95);
    CHECK(payFor({.match = against(AIDifficulty::Medium, snooker), .won = true, .highBreak = 147}).sum() == 140);
    CHECK(payFor({.match = against(AIDifficulty::Medium), .won = true, .cleared = true, .givenUp = true}).sum() == 0);
}

TEST_CASE("Chalk: losing on purpose earns nothing", "[store][chalk]") {
    const auto lost = [](MatchConfig c, int balls, bool online = false) { return payFor({.match = c, .online = online, .balls = balls}).sum(); };
    CHECK(lost(against(AIDifficulty::Pro), 0) == 0); // The 8 straight away, or only watching
    CHECK(lost(against(AIDifficulty::Pro), 1) == 5);
    CHECK(lost(against(AIDifficulty::Pro), 4) == 20);
    CHECK(lost(against(AIDifficulty::Pro), 7) == 20);
    CHECK(lost(against(AIDifficulty::Medium), 3) == 15);
    CHECK(lost(against(AIDifficulty::Easy), 2) == 10);
    CHECK(lost(against(AIDifficulty::Medium, GameRulesetType::Snooker), 3) == 15);
    CHECK(lost(against(AIDifficulty::Medium, GameRulesetType::Snooker), 9) == 45);
    MatchConfig two = against(AIDifficulty::Medium);
    two.playMode = PlayMode::Local2Player;
    CHECK(lost(two, 0, true) == 0);
    // Nor does a friend who throws racks away pay the other one
    const auto won = [&](MatchConfig c, int balls, bool ownPot, bool online) { return payFor({.match = c, .online = online, .won = true, .balls = balls, .byOwnPot = ownPot}).sum(); };
    CHECK(won(two, 0, false, true) == 0);
    CHECK(won(two, 2, false, true) == 20);
    CHECK(won(two, 7, false, true) == 30);
    CHECK(won(two, 1, true, true) == 30);                             // The 9 off the break
    CHECK(won(against(AIDifficulty::Medium), 0, false, false) == 30); // The computer throws nothing away
}

TEST_CASE("Chalk: a ranked rack pays by how good the rival is", "[store][chalk][rank]") {
    const auto won = [](rank::Tier tier) {
        const MatchConfig c = rank::matchFor(GameRulesetType::Heyball, static_cast<int>(tier) * rank::kPerTier, 5);
        return payFor({.match = c, .won = true, .balls = 8, .ranked = tier}).sum();
    };
    CHECK(won(rank::Tier::Chalk) == payFor({.match = against(AIDifficulty::Easy), .won = true}).sum()); // The rival is the same
    CHECK(won(rank::Tier::Bronze) == 20);
    CHECK(won(rank::Tier::Silver) == 30);
    CHECK(won(rank::Tier::Jade) == 30);
    CHECK(won(rank::Tier::Diamond) == 40);
    CHECK(won(rank::Tier::BlackEight) == payFor({.match = against(AIDifficulty::Pro), .won = true}).sum());
}

TEST_CASE("Chalk: a rack that begins half played pays half", "[store][chalk]") {
    CHECK(payFor({.match = against(AIDifficulty::Medium), .won = true, .balls = 5, .shortened = true}).sum() == 15);
    CHECK(payFor({.match = against(AIDifficulty::Medium, GameRulesetType::Snooker), .won = true, .balls = 8, .shortened = true}).sum() == 45);
}

TEST_CASE("Chalk: a rack given up is known in every game", "[store][chalk]") {
    for (const GameRulesetType game : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::ChineseNineBall, GameRulesetType::Snooker, GameRulesetType::AmericanEightBall}) {
        CAPTURE(static_cast<int>(game));
        MatchController mc;
        mc.startMatch(against(AIDifficulty::Medium, game));
        CHECK_FALSE(finishedRack(mc, 0, false, false).givenUp);
        mc.concedeFrame();
        const Rack r = finishedRack(mc, 0, false, false);
        CHECK(r.givenUp);
        CHECK_FALSE(r.won);
        CHECK(finishedRack(mc, 1, true, false).won);
        CHECK(payFor(r).sum() == 0);
        CHECK(payFor(finishedRack(mc, 1, true, false)).sum() == 0); // Nor the one it was given to
        mc.startNextFrame();
        CHECK_FALSE(finishedRack(mc, 0, false, false).givenUp);
    }
}

TEST_CASE("Chalk: each rack is booked once", "[store][chalk]") {
    Purse p;
    CHECK(bookRack(p, 77, 1, 30));
    CHECK_FALSE(bookRack(p, 77, 1, 30)); // Played again, or continued from before its end
    CHECK(p.chalk == 30);
    CHECK(bookRack(p, 77, 2, 15));
    CHECK_FALSE(bookRack(p, 77, 1, 30));
    CHECK(bookRack(p, 78, 1, 40)); // The next match
    CHECK(p.chalk == 85);
    p.chalk = kMostChalk - 5;
    CHECK(bookRack(p, 79, 1, 40));
    CHECK(p.chalk == kMostChalk);
}

TEST_CASE("Chalk: a match put away has still been paid when others came in between", "[store][chalk]") {
    Purse p;
    CHECK(bookRack(p, 77, 1, 30));
    CHECK(bookRack(p, 78, 1, 30)); // With a friend online
    CHECK_FALSE(bookRack(p, 77, 1, 30));
    CHECK(bookRack(p, 77, 2, 30));
    CHECK_FALSE(bookRack(p, 78, 1, 30));
    const auto back = parsePurse(serializePurse(p));
    REQUIRE(back);
    Purse again = *back;
    CHECK_FALSE(bookRack(again, 77, 2, 30));
    CHECK_FALSE(bookRack(again, 78, 1, 30));
}

TEST_CASE("Chalk: the once-only rewards", "[store][chalk]") {
    Purse p;
    career::Progress career;
    training::Progress trained;
    CHECK(bookOnceOnly(p, career, trained, 0).sum() == 0);
    career.rivals[0] = {1, 1, true, false};
    CHECK(bookOnceOnly(p, career, trained, 0).sum() == 30); // Two stars
    CHECK(bookOnceOnly(p, career, trained, 0).sum() == 0);
    for (auto& r : career.rivals) r = {1, 1, true, true};
    trained.done.fill(true);
    for (int d = 0; d < training::kDrills; ++d) trained.best[static_cast<std::size_t>(d)] = training::exercise(training::kLessons + d).starsAt[2];
    const OnceOnly all = bookOnceOnly(p, career, trained, 0); // An old player at the first start with a store
    CHECK((all.stars == 58 && all.lessons == 7 && all.drillStars == 36));
    CHECK(p.chalk == 60 * 15 + 7 * 10 + 36 * 10);
    CHECK(p.chalk == 1330);
    CHECK(bookOnceOnly(p, career, trained, 3).sum() == 120); // Three chapters of the stories
    CHECK(bookOnceOnly(p, career, trained, 3).sum() == 0);
    p.chalk = 1330;
    career = {}; // The career file was lost
    career.rivals[0] = {1, 1, false, false};
    CHECK(bookOnceOnly(p, career, trained, 0).sum() == 0);
    CHECK(p.chalk == 1330);
}

TEST_CASE("Purse: a file from before the stories still opens", "[store][purse]") {
    Purse p;
    p.chalk = 77;
    p.chapters = 4;
    std::string file = serializePurse(p);
    CHECK(parsePurse(file)->chapters == 4);
    const std::size_t at = file.find("paid_chapters=4\n");
    REQUIRE(at != std::string::npos);
    file.erase(at, 16);
    REQUIRE(parsePurse(file));
    CHECK((parsePurse(file)->chalk == 77 && parsePurse(file)->chapters == 0));
}

TEST_CASE("Purse: buying is all or nothing", "[store][purse]") {
    const Folder folder("3d-pool-purse-buy");
    const auto file = purseFile(folder.at);
    CHECK(file.filename() == "chalk.ini");
    Purse p;
    p.chalk = 450;
    const Offer cue = one({"cue", "jade", "jump"});
    const auto now = [&] { return Holdings{kFresh, 0, &p.bought}; };
    CHECK(buy(p, now(), cue, file) == Sale::Done);
    CHECK(p.chalk == 250);
    CHECK(cues::owned(now(), cues::styleIndex("jade"), cues::Type::Jump));
    CHECK(buy(p, now(), cue, file) == Sale::Owned); // Two quick presses
    CHECK(p.chalk == 250);
    const auto kept = loadPurse(file);
    REQUIRE(kept);
    CHECK(serializePurse(*kept) == serializePurse(p)); // Written before it is shown

    CHECK(buy(p, now(), one({"entrance", "thebreak"}), file) == Sale::TooLittle);
    CHECK(buy(p, now(), one({"cue", "ember", "play"}), file) == Sale::NotForChalk);
    CHECK(buy(p, now(), one({"cue", "crown", "play"}), file) == Sale::NotForChalk); // Won, never sold
    CHECK(buy(p, now(), {}, file) == Sale::NotForChalk);
    CHECK(p.chalk == 250);
    CHECK(p.bought.words() == std::vector<std::string>{"cue:jade:jump"});

    p.chalk = 5000;
    std::ofstream(folder.at / "blocked") << "a file where a folder should be";
    CHECK(buy(p, now(), one({"frame", "walnut"}), folder.at / "blocked" / "chalk.ini") == Sale::NotSaved);
    CHECK(p.chalk == 5000);
    CHECK(p.bought.words().size() == 1);

    CHECK(buy(p, now(), allFour(cues::styleIndex("jade")), file) == Sale::Done); // The three that are missing
    CHECK(p.chalk == 5000 - 450);
    CHECK(p.bought.words().size() == 4);
    CHECK(buy(p, now(), setOf("regular").offer, file) == Sale::Done);
    CHECK(p.chalk == 5000 - 450 - 1100);
    CHECK(missing(now(), setOf("regular").offer).empty());
}

TEST_CASE("Purse: the file", "[store][purse]") {
    Purse p;
    p.chalk = 1234;
    p.paid[0] = {0xFEDCBA9876543210ULL, 3};
    p.stars = 12, p.lessons = 7, p.drillStars = 20;
    p.bought.add("frame:walnut");
    p.bought.add("cue:jade:play");
    const std::string text = serializePurse(p);
    const auto back = parsePurse(text);
    REQUIRE(back);
    CHECK(serializePurse(*back) == text);
    CHECK((back->chalk == 1234 && back->paid[0].match == p.paid[0].match && back->paid[0].rack == 3 && back->drillStars == 20));
    CHECK(parsePurse(serializePurse({})));
    Purse again = *back;
    CHECK_FALSE(bookRack(again, p.paid[0].match, 3, 30));

    for (std::size_t n = 0; n + 1 < text.size(); ++n) CHECK_FALSE(parsePurse(text.substr(0, n))); // Cut off anywhere
    const auto with = [&](const std::string& from, const std::string& to) {
        std::string t = text;
        const std::size_t at = t.find(from);
        REQUIRE(at != std::string::npos);
        return parsePurse(t.replace(at, from.size(), to));
    };
    CHECK_FALSE(with("chalk=1234", "chalk=-5"));
    CHECK_FALSE(with("chalk=1234", "chalk=99999999999999"));
    CHECK_FALSE(with("chalk=1234", "chalk=12a"));
    CHECK_FALSE(with("frame:walnut", "frame:nope"));
    CHECK_FALSE(with("frame:walnut", "frame:neon"));     // For Golden Eights
    CHECK_FALSE(with("frame:walnut", "frame:gold"));     // Won
    CHECK_FALSE(with("frame:walnut", "cue:jade"));
    CHECK_FALSE(with("version=1", "version=2"));
    CHECK_FALSE(with(":3,", ":-3,"));
    CHECK_FALSE(with(":3,", ","));
    CHECK_FALSE(with(":3,", ":3,5:1,"));

    const Folder folder("3d-pool-purse-file");
    const auto file = purseFile(folder.at);
    bool unreadable = false;
    CHECK_FALSE(loadPurse(file, &unreadable));
    CHECK_FALSE(unreadable);
    CHECK(savePurse(p, file));
    p.chalk = 2000;
    CHECK(savePurse(p, file));
    std::ofstream(file) << "nonsense";
    REQUIRE(loadPurse(file, &unreadable)); // From the backup
    CHECK_FALSE(unreadable);
    CHECK(loadPurse(file)->chalk == 1234);
    std::ofstream(file) << "nonsense";
    std::ofstream(folder.at / "chalk.ini.bak") << "nonsense";
    CHECK_FALSE(loadPurse(file, &unreadable));
    CHECK(unreadable);
    CHECK(std::filesystem::exists(folder.at / "chalk.ini.damaged"));
}

TEST_CASE("Chalk: an unfinished match knows what it has paid", "[store][chalk]") {
    MatchController mc;
    mc.startMatch(against(AIDifficulty::Medium));
    moments::SavedMatch m{mc.config(), -1, mc.standing(), {}, card::Watch{}};
    std::string before = moments::packAsBefore(m); // As the last version wrote it: without the field at the end
    before.resize(before.size() - 4);
    uint64_t sum = 0xCBF29CE484222325ULL; // Its checksum stands in the second eight characters
    for (const char c : before.substr(16)) sum = (sum ^ static_cast<uint8_t>(c)) * 0x100000001B3ULL;
    for (std::size_t i = 0; i < 8; ++i) before[8 + i] = static_cast<char>(sum >> (8 * i));
    m.chalk = 45;
    const auto back = moments::unpackMatch(moments::packMatch(m));
    REQUIRE(back);
    CHECK(back->chalk == 45);
    const auto old = moments::unpackMatch(before);
    REQUIRE(old);
    CHECK((old->chalk == 0 && old->watch));
    m.watch.reset(); // A file from before there were cards
    CHECK(moments::unpackMatch(moments::packAsBefore(m))->chalk == 0);
}

TEST_CASE("Chalk: the line on the result", "[store][chalk]") {
    const InEnglish english;
    CHECK(ui::chalkLine({.rack = 30}, 30, false) == "+30 Chalk");
    CHECK(ui::chalkLine({.rack = 30, .clearance = 25}, 55, false) == "+55 Chalk  ·  25 for clearing the table");
    CHECK(ui::chalkLine({.rack = 45, .bigBreak = 50}, 95, false) == "+95 Chalk  ·  50 for the big break");
    CHECK(ui::chalkLine({.rack = 30}, 75, true) == "+30 Chalk  ·  75 in this match");
    CHECK(ui::chalkLine({.rack = 30}, 30, true) == "+30 Chalk"); // One rack: nothing to add up
    CHECK(ui::chalkLine({}, 45, true) == "45 Chalk in this match"); // The last rack was given up
    CHECK(ui::chalkLine({}, 0, true).empty());
    CHECK(ui::chalkLine({}, 45, false).empty());
    text::setLanguage(text::Language::Chinese);
    CHECK(ui::chalkLine({.rack = 30}, 75, true) == "+30巧粉  ·  本场共75");
}

TEST_CASE("Chalk: a file by name for checks", "[store][chalk]") {
    const char* args[] = {"3d-pool", "--chalk-file", "x.ini"};
    app::LaunchOptions o{};
    CHECK(app::parseLaunchOptions(3, const_cast<char**>(args), o).empty());
    CHECK(o.chalkPath == "x.ini");
    CHECK_FALSE(app::parseLaunchOptions(2, const_cast<char**>(args), o).empty());
}

TEST_CASE("Cloths: nine that can be told apart", "[store]") {
    const auto& all = career::cloths();
    for (int i = 0; i < career::kLooks; ++i) {
        const auto& a = all[static_cast<std::size_t>(i)];
        CHECK(a.eight == (a.id == "midnight"));
        for (int k = 0; k < i; ++k) {
            const auto& b = all[static_cast<std::size_t>(k)];
            const int r = a.swatch.r - b.swatch.r, g = a.swatch.g - b.swatch.g, bl = a.swatch.b - b.swatch.b;
            CAPTURE(a.id, b.id);
            CHECK(r * r + g * g + bl * bl > 45 * 45);
        }
    }
}

TEST_CASE("Cloths: one by name for pictures", "[store]") {
    const char* args[] = {"3d-pool", "--cloth", "Midnight"};
    app::LaunchOptions o{};
    CHECK(app::parseLaunchOptions(3, const_cast<char**>(args), o).empty());
    CHECK(o.cloth == "midnight");
    args[2] = "velvet";
    CHECK_FALSE(app::parseLaunchOptions(3, const_cast<char**>(args), o).empty());
}
