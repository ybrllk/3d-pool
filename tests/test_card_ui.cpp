// The "My card" screen: what it says, where everything goes on every window, and how the card moves.
#include <catch2/catch_test_macros.hpp>

#include "app/card/entrance.hpp"
#include "app/ui/card_model.hpp"

#include <cmath>

using namespace snooker;
using namespace snooker::ui;
using card::Begins;
using card::Part;

namespace {

bool apart(const UiRect& a, const UiRect& b) { return a.right() <= b.x || b.right() <= a.x || a.bottom() <= b.y || b.bottom() <= a.y; }

int countOf(Part p) { return static_cast<int>(card::itemsOf(p).size()); }

} // namespace

TEST_CASE("Card figures: a dash until there is something to say", "[card][ui]") {
    text::setLanguage(text::Language::English);
    CardFigures f = cardFigures({});
    for (const std::string& s : {f.won, f.bestRun, f.highBreak, f.matches, f.matchesWon, f.cleared}) CHECK(s == "-");

    moments::Records r{};
    r.played = 3, r.won = 2, r.bestRun = 7;
    f = cardFigures(r);
    CHECK(f.won == "67%");
    CHECK(f.bestRun == "7");
    CHECK(f.highBreak == "-");
    CHECK(f.matches == "3");
    CHECK(f.matchesWon == "2");
    CHECK(f.cleared == "0"); // Played, and none cleared yet
    r.won = 0, r.highBreak = 104, r.racksCleared = 12;
    f = cardFigures(r);
    CHECK((f.won == "0%" && f.matchesWon == "0" && f.highBreak == "104" && f.cleared == "12"));
}

TEST_CASE("The card screen fits every window", "[card][ui]") {
    const std::array<std::array<float, 2>, 6> sizes{{{1024, 576}, {1280, 720}, {1600, 900}, {2560, 1080}, {3840, 2160}, {1024, 1200}}};
    for (const auto& [w, h] : sizes) {
        const float s = uiScale(w, h);
        for (int p = 0; p < card::kParts; ++p) {
            CAPTURE(w, h, p);
            const int n = countOf(static_cast<Part>(p));
            const CardLayout l = cardLayout(w, h, s, n, 0.0f);
            const auto inside = [&](const UiRect& r) { return r.w > 0.0f && r.h > 0.0f && r.x >= 0.0f && r.y >= 0.0f && r.right() <= w + 0.01f && r.bottom() <= h + 0.01f; };
            std::vector<UiRect> pieces{l.card, l.home, l.turnOver, l.rename, l.entrance, l.note};
            for (const UiRect& r : l.parts) pieces.push_back(r);
            CHECK((inside(l.stage) && inside(l.bar)));
            CHECK(l.stage.bottom() <= l.bar.y + 0.01f);
            CHECK(l.card.bottom() < l.stage.bottom());
            CHECK(l.card.y > 100.0f * s); // Under the name of the screen
            CHECK(l.card.h > 0.45f * std::min(h, 900.0f * s));
            CHECK(std::abs(l.card.w / l.card.h - 560.0f / 353.0f) < 0.01f);
            for (std::size_t i = 0; i < pieces.size(); ++i) {
                CAPTURE(i);
                CHECK(inside(pieces[i]));
                for (std::size_t k = 0; k < i; ++k) CHECK(apart(pieces[i], pieces[k]));
            }
            REQUIRE(l.strip.size() == static_cast<std::size_t>(n));
            for (std::size_t i = 0; i < l.strip.size(); ++i) {
                CHECK((l.strip[i].y >= l.bar.y && l.strip[i].bottom() <= h));
                for (const UiRect& r : l.parts) CHECK(apart(l.strip[i], r));
                CHECK(apart(l.strip[i], l.note));
                if (i > 0) CHECK(apart(l.strip[i], l.strip[i - 1]));
            }
            for (const float from : {0.0f, cardMaxScroll(n, w, s)})
                for (int i = 0; i < n; ++i) {
                    const float to = cardScrollTo(i, n, from, w, s);
                    const UiRect r = cardLayout(w, h, s, n, to).strip[static_cast<std::size_t>(i)];
                    CHECK((r.x >= 0.0f && r.right() <= w));
                }
        }
    }
}

TEST_CASE("Card screen: what is owned goes on the card at once, the rest can only be looked at", "[card][ui]") {
    text::setLanguage(text::Language::English);
    const career::Progress none{};
    const items::Holdings mine{none, items::bit(items::Deed::Century)};
    card::Look look{};
    CardChoice c{};

    CHECK_FALSE(chooseCardItem(mine, look, c, 1)); // Walnut is for the store
    CHECK((c.item == 1 && look[0] == 0));
    CHECK(cardShown(mine, look, c)[0] == 1); // Seen on the card all the same
    CardItemView v = cardItem(mine, look, Part::Frame, 1);
    CHECK((v.name == "Walnut" && !v.how.empty() && !v.inUse));
    CHECK(v.sold); // Its button leads to the store
    v = cardItem(mine, look, Part::Frame, 0);
    CHECK_FALSE(v.sold);
    CHECK((v.name == "Plain" && v.how.empty() && v.inUse));

    chooseCardPart(mine, look, c, Part::Background);
    CHECK((c.part == Part::Background && c.item == 0));
    CHECK(cardShown(mine, look, c)[0] == 0); // The frame that was only looked at is gone
    CHECK(chooseCardItem(mine, look, c, 1));
    CHECK(look[1] == 1);
    CHECK_FALSE(chooseCardItem(mine, look, c, 1)); // Nothing new
    CHECK_FALSE(chooseCardItem(mine, look, c, 0) == false);
    CHECK(chooseCardItem(mine, look, c, 1));
    chooseCardPart(mine, look, c, Part::Title);
    chooseCardPart(mine, look, c, Part::Background);
    CHECK(c.item == 1); // Back on the one in use

    // Both ends of the strip hold
    chooseCardItem(mine, look, c, -1);
    CHECK(c.item == 0);
    chooseCardItem(mine, look, c, 99);
    CHECK(c.item == countOf(Part::Background) - 1);

    // A title that was won says what for; one that was not says how
    const int century = card::titleFor(items::Deed::Century), champion = card::titleFor(items::Deed::Champion);
    chooseCardPart(mine, look, c, Part::Title);
    CHECK(chooseCardItem(mine, look, c, century));
    v = cardItem(mine, look, Part::Title, century);
    CHECK((v.inUse && v.how.empty() && v.rule == items::deedRule(items::Deed::Century)));
    v = cardItem(mine, look, Part::Title, champion);
    CHECK((!v.inUse && v.how == "Beat Grandmaster Yun" && !v.rule.empty()));

    // Chosen once and lost with its file: the plain one is on the card and in use
    const items::Holdings lost{none, 0};
    CHECK(cardShown(lost, look, {Part::Frame, 0})[2] == 0);
    CHECK(cardItem(lost, look, Part::Title, 0).inUse);
    chooseCardPart(lost, look, c, Part::Title);
    CHECK(c.item == 0);
}

TEST_CASE("An entrance: once, against the computer or a friend, when a match begins", "[card]") {
    MatchConfig m{};
    m.playMode = PlayMode::VsAI;
    CHECK(card::hasEntrance(m, Begins::New, false, true));
    CHECK_FALSE(card::hasEntrance(m, Begins::New, false, false)); // Switched off
    CHECK_FALSE(card::hasEntrance(m, Begins::Rematch, false, true));
    CHECK_FALSE(card::hasEntrance(m, Begins::Continued, false, true));
    m.lag = true; // Before the lag, which comes first
    CHECK(card::hasEntrance(m, Begins::New, false, true));
    m.lag = false;
    m.playMode = PlayMode::Local2Player;
    CHECK_FALSE(card::hasEntrance(m, Begins::New, false, true));
    CHECK(card::hasEntrance(m, Begins::New, true, true)); // A friend is somewhere else
    CHECK_FALSE(card::hasEntrance(m, Begins::Rematch, true, true));
    m.playMode = PlayMode::FreePractice;
    CHECK_FALSE(card::hasEntrance(m, Begins::New, false, true));
}

TEST_CASE("Every entrance starts out of sight and comes to rest in time", "[card]") {
    for (int e = 0; e < countOf(Part::Entrance); ++e) {
        CAPTURE(e);
        const auto unseen = [](const card::CardPose& p) { return p.alpha <= 0.01f || p.scale <= 0.01f || p.reveal <= 0.01f; };
        const auto rests = [](const card::CardPose& p) {
            return std::abs(p.x) + std::abs(p.y) + std::abs(p.tilt) < 1e-3f && std::abs(p.scale - 1.0f) < 1e-3f && p.alpha > 0.999f && p.reveal > 0.999f && (p.shine < 0.0f || p.shine >= 1.0f);
        };
        CHECK(unseen(card::entrancePose(e, 0.0)));
        CHECK(rests(card::entrancePose(e, card::kEntrance - 0.3)));
        CHECK(rests(card::winPose(e, 0.0)));
        CHECK(rests(card::winPose(e, card::kWin)));
        CHECK(card::entranceExtras(e, card::kEntrance).count == 0);
        CHECK(card::winExtras(e, card::kWin).count == 0);

        bool moves = false, winMoves = false;
        card::CardPose before = card::entrancePose(e, 0.0);
        for (double t = 0.0; t <= card::kEntrance; t += 1.0 / 60.0) {
            CAPTURE(t);
            const card::CardPose p = card::entrancePose(e, t), w = card::winPose(e, t);
            CHECK((p.alpha >= 0.0f && p.alpha <= 1.0f && p.scale >= 0.0f && p.scale <= 1.8f && p.reveal >= 0.0f && p.reveal <= 1.0f && p.shine <= 1.0f));
            CHECK((w.alpha > 0.0f && w.scale >= 0.99f && w.scale <= 1.1f && w.reveal == 1.0f)); // Never away from the result
            CHECK(std::abs(p.x - before.x) + std::abs(p.y - before.y) < 0.15f); // No jumps
            before = p;
            moves = moves || !rests(p);
            winMoves = winMoves || !rests(w) || card::winExtras(e, t).count > 0;
            for (const auto& extras : {card::entranceExtras(e, t), card::winExtras(e, t)})
                for (const card::Extra& x : extras.list()) CHECK((x.alpha > 0.0f && x.alpha <= 1.0f && x.size > 0.0f && x.look >= 0));
        }
        CHECK((moves && winMoves));
        // Any other moment is safe to ask for
        CHECK(unseen(card::entrancePose(e, -1.0)));
        CHECK(rests(card::entrancePose(e, 100.0)));
    }
    CHECK(card::entrancePose(99, 1.0).alpha == card::entrancePose(0, 1.0).alpha); // An unknown one is the plain one
}

TEST_CASE("The entrance and the card beside the result fit every window", "[card][ui]") {
    const std::array<std::array<float, 2>, 6> sizes{{{1024, 576}, {1280, 720}, {1600, 900}, {2560, 1080}, {3840, 2160}, {1024, 1200}}};
    for (const auto& [w, h] : sizes) {
        CAPTURE(w, h);
        const float s = uiScale(w, h);
        const auto inside = [&](const UiRect& r, float edge) { return r.w > 0.0f && r.h > 0.0f && r.x >= edge && r.y >= edge && r.right() <= w - edge && r.bottom() <= h - edge; };
        // The card swells by 6% at a win and leans by 2 degrees
        const EntranceLayout one = entranceLayout(w, h, s, false), two = entranceLayout(w, h, s, true);
        CHECK(inside(one.mine, 30.0f * s));
        CHECK(one.vs.x > one.mine.right() + 20.0f * s);
        CHECK(inside(one.vs, 20.0f * s));
        CHECK(one.vs.w > 380.0f * s);
        CHECK(one.words.bottom() < h);
        CHECK(one.words.y > one.mine.bottom() + 20.0f * s);
        for (const EntranceLayout& l : {one, two}) {
            CHECK(inside(l.skip, 10.0f * s));
            CHECK(apart(l.skip, l.mine));
            CHECK(apart(l.skip, l.words));
        }
        CHECK((inside(two.mine, 30.0f * s) && inside(two.theirs, 30.0f * s)));
        CHECK(two.theirs.x > two.mine.right());
        CHECK((apart(two.skip, two.theirs) && apart(two.vs, two.theirs) && apart(two.vs, two.mine)));
        CHECK(two.mine.w == two.theirs.w);

        const float panel = 640.0f * s;
        const WinLayout win = winLayout(w, h, s, panel);
        CHECK(inside(win.card, 30.0f * s));
        CHECK(win.panelX - 0.5f * panel > win.card.right() + 25.0f * s);
        CHECK(win.panelX + 0.5f * panel < w - 105.0f * s); // Clear of the menu button
    }
}
