#include "app/app_settings.hpp"
#include "app/card/card_art.hpp"
#include "app/card/card_items.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/items/ownership.hpp"
#include "app/settings_io.hpp"
#include "app/text/language.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace snooker;
using namespace snooker::card;
using items::Deed;
using items::How;
using items::Need;

namespace {

struct InEnglish {
    text::Language was = text::language();
    InEnglish() { text::setLanguage(text::Language::English); }
    ~InEnglish() { text::setLanguage(was); }
};

career::Progress beatenUpTo(int rival, bool everyStar = false) {
    career::Progress p;
    for (int i = 0; i <= rival; ++i) p.rivals[static_cast<std::size_t>(i)] = {1, 1, everyStar, everyStar};
    return p;
}

constexpr std::array<Part, kParts> kEvery{Part::Frame, Part::Background, Part::Title, Part::Ball, Part::Entrance};

const Item& item(Part part, std::string_view id) {
    const int i = itemIndex(part, id);
    REQUIRE(itemsOf(part)[static_cast<std::size_t>(i)].id == id);
    return itemsOf(part)[static_cast<std::size_t>(i)];
}

void needs(Part part, std::string_view id, How how, int value = 0) {
    INFO(id);
    const Need& n = item(part, id).need;
    CHECK(n.how == how);
    CHECK(n.value == value);
}

constexpr int deed(Deed d) { return static_cast<int>(d); }

} // namespace

TEST_CASE("Card: every part has a plain item that everyone has, and no word twice", "[card]") {
    const InEnglish en;
    for (const Part part : kEvery) {
        const auto all = itemsOf(part);
        REQUIRE(all.size() >= 7);
        CHECK(all[0].need.how == How::Free);
        std::set<std::string> ids, names;
        for (int i = 0; i < static_cast<int>(all.size()); ++i) {
            const Item& it = all[static_cast<std::size_t>(i)];
            CHECK(ids.insert(std::string(it.id)).second);
            CHECK(names.insert(itemName(part, i)).second);
            CHECK(it.id.size() <= 24); // It is sent to a friend
            CHECK(itemIndex(part, it.id) == i);
            for (const char c : it.id) CHECK(((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')));
        }
        CHECK(itemIndex(part, "no such thing") == 0);
        CHECK(itemIndex(part, "") == 0);
    }
    CHECK(itemName(Part::Ball, itemIndex(Part::Ball, "12")) == "The 12");
}

TEST_CASE("Card: what each item takes", "[card]") {
    constexpr int kYun = 19, kSable = 9;
    needs(Part::Frame, "plain", How::Free);
    needs(Part::Frame, "walnut", How::Chalk, 250);
    needs(Part::Frame, "rail", How::Chalk, 400);
    needs(Part::Frame, "silver", How::Boss, kSable);
    needs(Part::Frame, "gold", How::Boss, kYun);
    needs(Part::Frame, "brass", How::Story, 0);
    needs(Part::Frame, "mended", How::Story, 3);
    needs(Part::Frame, "porcelain", How::Gold, 20);
    needs(Part::Frame, "neon", How::Gold, 20);
    needs(Part::Background, "red", How::Free);
    needs(Part::Background, "green", How::Free);
    needs(Part::Background, "night", How::Chalk, 200);
    needs(Part::Background, "rack", How::Chalk, 300);
    needs(Part::Background, "chalkdust", How::Chalk, 300);
    needs(Part::Background, "spotlight", How::Stars, 60);
    needs(Part::Background, "firstlight", How::Story, 1);
    needs(Part::Background, "quietroom", How::Story, 5);
    needs(Part::Background, "lanterns", How::Gold, 20);
    needs(Part::Background, "city", How::Gold, 20);
    for (int n = 1; n <= 15; ++n) needs(Part::Ball, std::to_string(n), How::Free);
    needs(Part::Ball, "dots", How::Chalk, 150);
    needs(Part::Ball, "marble", How::Chalk, 250);
    needs(Part::Ball, "moon", How::Chalk, 250);
    needs(Part::Ball, "black", How::Deed, deed(Deed::Century));
    needs(Part::Ball, "gold8", How::Boss, kYun);
    needs(Part::Ball, "blank", How::Story, 2);
    needs(Part::Ball, "twosides", How::Story, 4);
    needs(Part::Ball, "porcelain", How::Gold, 20);
    needs(Part::Entrance, "shine", How::Free);
    needs(Part::Entrance, "ballfirst", How::Free);
    needs(Part::Entrance, "chalkcloud", How::Chalk, 300);
    needs(Part::Entrance, "thebreak", How::Chalk, 400);
    needs(Part::Entrance, "crowned", How::Boss, kYun);
    needs(Part::Entrance, "neon", How::Gold, 20);
    needs(Part::Entrance, "lanterns", How::Gold, 20);
    needs(Part::Title, "newhere", How::Free);
    for (const char* id : {"nightowl", "chalkthief", "loudbreaker", "onemore"}) needs(Part::Title, id, How::Chalk, 100);
    for (const char* id : {"tablehog", "luckybounce", "blamescloth", "sincelunch"}) needs(Part::Title, id, How::Chalk, 150);
    needs(Part::Title, "champion", How::Deed, deed(Deed::Champion));
    needs(Part::Title, "rackrunner", How::Deed, deed(Deed::RackRunner));
    needs(Part::Title, "century", How::Deed, deed(Deed::Century));
    needs(Part::Title, "cleanhands", How::Deed, deed(Deed::CleanHands));
    needs(Part::Title, "biggold", How::Deed, deed(Deed::BigGold));
    needs(Part::Title, "giantkiller", How::Deed, deed(Deed::GiantKiller));
    needs(Part::Title, "comeback", How::Deed, deed(Deed::Comeback));
    needs(Part::Title, "straightshooter", How::Deed, deed(Deed::StraightShooter));
    int story = 0;
    for (const char* id : {"keeper", "earlybird", "nobody", "secondwind", "localnow", "donotdisturb"}) needs(Part::Title, id, How::Story, story++);
    CHECK(itemsOf(Part::Frame).size() == 13);
    CHECK(itemsOf(Part::Background).size() == 16);
    CHECK(itemsOf(Part::Ball).size() == 23);
    CHECK(itemsOf(Part::Entrance).size() == 7);
    CHECK(itemsOf(Part::Title).size() == 23);
    CHECK(itemsOf(Part::Ball)[0].id == "8"); // The ball of the game's name for a new player
}

TEST_CASE("Card: a title that claims skill is won, never sold", "[card]") {
    int won = 0;
    std::set<int> deeds;
    for (int i = 0; i < static_cast<int>(itemsOf(Part::Title).size()); ++i) {
        const Need& n = itemsOf(Part::Title)[static_cast<std::size_t>(i)].need;
        CHECK(n.how != How::Gold);
        CHECK(isSkill(i) == (n.how == How::Deed || n.how == How::Story));
        if (n.how == How::Deed) ++won, deeds.insert(n.value);
    }
    for (int d = 0; d < items::kDeeds; ++d) CHECK(itemsOf(Part::Title)[static_cast<std::size_t>(titleFor(static_cast<Deed>(d)))].need.value == d);
    CHECK(won == items::kDeeds);
    CHECK(deeds.size() == static_cast<std::size_t>(items::kDeeds)); // Every deed has its title
    CHECK_FALSE(isSkill(-1));
    CHECK_FALSE(isSkill(1000));
}

TEST_CASE("Owning: one answer for every kind of thing", "[card]") {
    const InEnglish en;
    const career::Progress fresh, city = beatenUpTo(9), all = beatenUpTo(19), stars = beatenUpTo(19, true);
    CHECK(items::has({fresh}, {}));
    CHECK_FALSE(items::has({beatenUpTo(8)}, {How::Boss, 9}));
    CHECK(items::has({city}, {How::Boss, 9}));
    CHECK_FALSE(items::has({all}, {How::Stars, 60}));
    CHECK(items::has({stars}, {How::Stars, 60}));
    CHECK_FALSE(items::has({all}, {How::Deed, deed(Deed::Century)}));
    CHECK(items::has({fresh, items::bit(Deed::Century)}, {How::Deed, deed(Deed::Century)}));
    CHECK_FALSE(items::has({fresh, items::bit(Deed::Century)}, {How::Deed, deed(Deed::Comeback)}));
    for (const How how : {How::Chalk, How::Gold, How::Story}) CHECK_FALSE(items::has({stars, ~0u}, {how, 1})); // Nothing to have them from
    CHECK(items::has({.career = fresh, .stories = 2u}, {How::Story, 1}));
    CHECK_FALSE(items::has({.career = fresh, .stories = 2u}, {How::Story, 0}));

    CHECK(items::howToGet({fresh}, {}).empty());
    CHECK(items::howToGet({fresh}, {How::Boss, 9}) == "Beat Captain Sable");
    CHECK(items::howToGet({city}, {How::Boss, 9}).empty());
    CHECK(items::howToGet({fresh}, {How::Chalk, 100}) == "100 Chalk");
    CHECK(items::howToGet({fresh}, {How::Story, 0}) == "Finish Four Tables");
    CHECK(items::howToGet({fresh}, {How::Deed, deed(Deed::Champion)}) == "Beat Grandmaster Yun");
    for (int d = 0; d < items::kDeeds; ++d) {
        CHECK_FALSE(items::howToGet({fresh}, {How::Deed, d}).empty());
        CHECK_FALSE(items::deedRule(static_cast<Deed>(d)).empty());
    }
}

TEST_CASE("Card: what is not the player's shows as the plain item", "[card]") {
    Look wanted{};
    wanted[static_cast<std::size_t>(Part::Frame)] = itemIndex(Part::Frame, "gold");
    wanted[static_cast<std::size_t>(Part::Background)] = itemIndex(Part::Background, "green");
    wanted[static_cast<std::size_t>(Part::Title)] = itemIndex(Part::Title, "century");
    wanted[static_cast<std::size_t>(Part::Ball)] = itemIndex(Part::Ball, "moon");
    const career::Progress fresh, all = beatenUpTo(19);
    const Look now = usable({fresh}, wanted), later = usable({all, items::bit(Deed::Century)}, wanted);
    CHECK(now == Look{0, itemIndex(Part::Background, "green"), 0, 0, 0});
    CHECK(later == Look{wanted[0], wanted[1], wanted[2], 0, 0});
    CHECK(known({-1, 99, 3, 1000000, 6}) == Look{0, 0, 3, 0, 6});
}

TEST_CASE("Card: the settings keep it by word", "[card]") {
    app::AppSettings s{};
    s.card = {itemIndex(Part::Frame, "silver"), itemIndex(Part::Background, "city"), itemIndex(Part::Title, "sincelunch"),
              itemIndex(Part::Ball, "3"), itemIndex(Part::Entrance, "neon")};
    s.entrances = false;
    const std::string file = app::serializeSettings(s);
    for (const char* line : {"frame=silver", "background=city", "title=sincelunch", "ball=3", "entrance=neon", "entrances=0"}) CHECK(file.find(line) != std::string::npos);
    std::vector<std::string> warnings;
    const app::AppSettings back = app::parseSettings(file, &warnings);
    CHECK(warnings.empty());
    CHECK(back.card == s.card);
    CHECK_FALSE(back.entrances);

    const app::AppSettings odd = app::parseSettings("[card]\nframe=platinum\nball=3\ntitle=\n", &warnings);
    CHECK(odd.card == Look{0, 0, 0, itemIndex(Part::Ball, "3"), 0});
    CHECK(odd.entrances);
    CHECK(warnings.size() == 2);
    s.card = {99, -5, 3, 1, 2};
    CHECK(app::sanitized(s).card == Look{0, 0, 3, 1, 2});
}

// ------------------------------------------------------------------------------------------- the painter
namespace {

uint32_t sumOf(const cues::Picture& p) {
    uint32_t h = 2166136261u;
    for (const uint8_t b : p.rgba) h = (h ^ b) * 16777619u;
    return h;
}
const uint8_t* pixel(const cues::Picture& p, int x, int y) { return &p.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(p.w) + static_cast<std::size_t>(x)) * 4]; }

double luminance(const uint8_t* c) {
    const auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c[0] / 255.0) + 0.7152 * lin(c[1] / 255.0) + 0.0722 * lin(c[2] / 255.0);
}

} // namespace

TEST_CASE("Card picture: clear round corners, and no two items alike", "[card]") {
    constexpr int kW = 280;
    std::set<uint32_t> frames, backgrounds, balls;
    for (int i = 0; i < static_cast<int>(itemsOf(Part::Frame).size()); ++i) {
        const cues::Picture p = paintFace(i, 0, kW), rim = paintFrame(i, kW);
        CHECK(p.h == heightFor(kW));
        CHECK(p.rgba.size() == static_cast<std::size_t>(p.w * p.h * 4));
        for (const auto& [x, y] : {std::pair{0, 0}, {kW - 1, 0}, {0, p.h - 1}, {kW - 1, p.h - 1}}) CHECK(pixel(p, x, y)[3] == 0);
        for (const auto& [x, y] : {std::pair{kW / 2, 1}, {1, p.h / 2}, {kW / 2, p.h / 2}, {kW - 2, p.h / 2}}) CHECK(pixel(p, x, y)[3] > 250);
        CHECK(pixel(rim, kW / 2, p.h / 2)[3] == 0); // Empty inside
        CHECK(sumOf(p) == sumOf(paintFace(i, 0, kW)));
        frames.insert(sumOf(p));
    }
    CHECK(frames.size() == itemsOf(Part::Frame).size());
    for (int i = 0; i < static_cast<int>(itemsOf(Part::Background).size()); ++i) backgrounds.insert(sumOf(paintBackground(i, kW)));
    CHECK(backgrounds.size() == itemsOf(Part::Background).size());
    for (int i = 0; i < static_cast<int>(itemsOf(Part::Ball).size()); ++i) {
        const cues::Picture b = paintBall(i, 90);
        CHECK(pixel(b, 0, 0)[3] == 0);
        CHECK(pixel(b, 45, 45)[3] == 255);
        balls.insert(sumOf(b));
        const std::string_view id = itemsOf(Part::Ball)[static_cast<std::size_t>(i)].id;
        CHECK(ballNumber(i) == (id == "gold8" ? 8 : id[0] >= '1' && id[0] <= '9' ? std::stoi(std::string(id)) : 0));
    }
    CHECK(balls.size() >= itemsOf(Part::Ball).size());
    CHECK(sumOf(paintFace(-3, 99, kW)) == sumOf(paintFace(0, 0, kW)));
}

TEST_CASE("Card picture: the writing can be read on every background", "[card]") {
    struct Area { const char* what; float x0, y0, x1, y1; }; // Where the title, the name and the figures go, in units
    for (const Area& a : {Area{"title", 40, 45, 300, 85}, Area{"name", 40, 268, 300, 325}, Area{"figures", 290, 262, 520, 325}}) {
        for (int i = 0; i < static_cast<int>(itemsOf(Part::Background).size()); ++i) {
            const cues::Picture p = paintBackground(i, 560);
            int hard = 0, all = 0;
            for (int y = static_cast<int>(a.y0); y < static_cast<int>(a.y1); ++y)
                for (int x = static_cast<int>(a.x0); x < static_cast<int>(a.x1); ++x, ++all) hard += 1.05 / (luminance(pixel(p, x, y)) + 0.05) < 3.0;
            INFO(a.what << " on " << itemsOf(Part::Background)[static_cast<std::size_t>(i)].id << ": " << hard << " of " << all);
            CHECK(hard * 25 < all); // A lit window or two may stand behind it
        }
    }
}

TEST_CASE("Card picture: the whole cue, from the tip to the rubber end", "[card][cues]") {
    std::set<uint32_t> seen;
    for (int style = 0; style < cues::kStyles; ++style) {
        for (const cues::Type t : {cues::Type::Play, cues::Type::Snooker}) {
            const cues::Picture p = cues::wholeCue(style, t, 640);
            REQUIRE(p.h == 20);
            CHECK(seen.insert(sumOf(p)).second);
            const auto thick = [&](int x) {
                int n = 0;
                for (int y = 0; y < p.h; ++y) n += pixel(p, x, y)[3] > 128;
                return n;
            };
            CHECK(thick(2) >= 3);
            CHECK(thick(630) > thick(2));
            for (int x = 0; x < 640; x += 7) CHECK(pixel(p, x, p.h / 2)[3] == 255); // In one piece
            CHECK(luminance(pixel(p, 638, p.h / 2)) < 0.05); // Rubber
        }
    }
    const cues::Picture p = cues::wholeCue(0, cues::Type::Play, 640); // The chalk is blue, the ferrule white, the shaft wood
    CHECK(pixel(p, 1, 10)[2] > pixel(p, 1, 10)[0] + 40);
    CHECK(luminance(pixel(p, 9, 10)) > luminance(pixel(p, 100, 10)));
    CHECK(pixel(p, 100, 10)[0] > pixel(p, 100, 10)[2] + 30);
}

TEST_CASE("Card picture: painted in a moment", "[card]") {
    const auto t0 = std::chrono::steady_clock::now();
    const cues::Picture p = paintFace(itemIndex(Part::Frame, "porcelain"), itemIndex(Part::Background, "lanterns"), 1024);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    INFO(ms << " ms");
    CHECK(ms < 400.0); // On a busy test machine; about a tenth of it alone
}

TEST_CASE("Card: an item by the words it is saved under", "[card]") {
    CHECK(card::itemNamed("frame:brass") == std::pair{card::Part::Frame, card::itemIndex(card::Part::Frame, "brass")});
    CHECK(card::itemNamed("title:keeper") == std::pair{card::Part::Title, card::itemIndex(card::Part::Title, "keeper")});
    CHECK_FALSE(card::itemNamed("frame:nothing"));
}
