// From a chapter to a match and back: its special start, its stars, the limit on power, the hero alone, and a match kept.
#include "app/story/telling.hpp"

#include "app/input/stroke_controller.hpp"
#include "app/moments/saved_match.hpp"
#include "app/settings_io.hpp"
#include "core/ai_player.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <functional>

using namespace snooker;
using namespace snooker::story;
using Catch::Approx;

namespace {

// Plays one step for whoever is at the table on the player's side.
struct Hand {
    AIPlayer ai;
    explicit Hand(AIDifficulty d = AIDifficulty::Medium, uint64_t seed = 5) { ai.configure(d, seed); }
    void step(MatchController& m, double limit = 1.0) {
        const RulesState& r = m.rulesState();
        if (r.phase == TurnPhase::FrameOver) return m.startNextFrame();
        if (r.phase == TurnPhase::Simulating || m.isAITurn()) return m.update(1.0 / 60.0);
        if (isPlacementPhase(r.phase)) {
            if (!m.placeCueBall(ai.planCuePlacement(m.ruleset(), r, m.table())))
                m.placeCueBall(m.geometry().findValidCueBallSpot(r.phase == TurnPhase::BallInHandBehindHeadString, r.phase == TurnPhase::PlaceCueInD, m.table()));
            return;
        }
        if (r.phase == TurnPhase::FoulDecision) return m.applyFoulChoice(ai.chooseFoulChoice(m.ruleset(), r, m.table()));
        if (r.phase == TurnPhase::PushOutDecision) return m.applyPushOutChoice(ai.choosePlayAfterPushOut(m.ruleset(), r, m.table()));
        if (r.phase == TurnPhase::BreakDecision) return m.applyBreakChoice(ai.chooseBreakChoice(m.ruleset(), r, m.table()));
        auto plan = ai.plan(m.ruleset(), m.physics(), r, m.table());
        plan.shot.cueSpeed = std::min(plan.shot.cueSpeed, limit * m.geometry().spec().maxCueSpeed);
        if (plan.pushOut) m.declarePushOut();
        m.setCalledPocket(plan.calledPocket);
        REQUIRE(m.executeShot(plan.shot));
    }
};

void legal(const TableState& t, const TableGeometry& g) { // On the slate, apart, and none in a pocket's mouth
    const double r = g.spec().ballRadius;
    for (const BallState& a : t.balls) {
        if (!a.inTable || a.pocketed) continue;
        CAPTURE(a.id);
        CHECK(std::abs(a.pos.x) < 0.5 * g.spec().playWidth - r);
        CHECK(std::abs(a.pos.z) < 0.5 * g.spec().playLength - r);
        for (const auto& p : g.pockets()) CHECK((Vec2{a.pos.x, a.pos.z} - p.mouthCenter).length() > 0.12);
        for (const BallState& b : t.balls)
            if (b.id > a.id && b.inTable && !b.pocketed) CHECK((a.pos - b.pos).length() > 2.3 * r);
    }
}

int ballsLeft(const TableState& t, const std::function<bool(const BallState&)>& which) {
    int n = 0;
    for (const BallState& b : t.balls) n += b.inTable && !b.pocketed && which(b);
    return n;
}

constexpr At kLate{0, 4, 0, 0}; // Four Tables, City Cup: 0 - 2 down

} // namespace

TEST_CASE("Story match: every match starts as its card says", "[story][play]") {
    for (int s = 0; s < static_cast<int>(stories().size()); ++s)
        for (int c = 0; c < kChapters; ++c)
            for (int o = 0; o < static_cast<int>(chapterAt({s, c}).options.size()); ++o)
                for (int i = 0; const Bout* b = boutAt({s, c, o, i}); ++i) {
                    CAPTURE(s, c, o, i);
                    const MatchConfig config = matchFor(*b, b->skill, 99);
                    MatchController m;
                    m.resumeMatch(config, startOf(*b, config));
                    CHECK((config.playMode == PlayMode::VsAI && config.aiPersona && config.aiPersona->skill == b->skill));
                    CHECK(config.aiPersona->style == someone(b->rival).style);
                    CHECK((config.ruleset == b->game && config.pockets == b->pockets && !config.drill && !config.lag));
                    CHECK(config.shotClockEnabled == (b->clock > 0));
                    if (b->clock > 0) CHECK(m.shotClockRemaining() == b->clock);
                    CHECK(m.framesWon() == b->racks);
                    CHECK(m.frameNumber() == 1 + b->racks[0] + b->racks[1]);
                    CHECK(m.matchWinner() < 0);
                    CHECK(m.activePlayer() == (b->rivalBreaks ? 1 : 0));
                    CHECK(m.rulesState().isBreakShot == (b->start == Start::Rack));
                    if (b->game == GameRulesetType::Snooker) CHECK(m.rulesState().scores == b->points);
                    if (b->start != Start::Rack) legal(m.table(), m.geometry());
                }
}

TEST_CASE("Story match: the end of a rack, four balls each", "[story][play]") {
    const Bout& b = *boutAt({0, 0});
    const MatchConfig config = matchFor(b, b.skill, 7);
    MatchController m;
    m.resumeMatch(config, startOf(b, config));
    const RulesState& r = m.rulesState();
    CHECK((r.phase == TurnPhase::Aiming && !r.tableOpen && r.playerGroup[0] == BallGroup::Solid && r.playerGroup[1] == BallGroup::Stripe));
    CHECK(ballsLeft(m.table(), [](const BallState& x) { return x.group == BallGroup::Solid; }) == 4);
    CHECK(ballsLeft(m.table(), [](const BallState& x) { return x.group == BallGroup::Stripe; }) == 4);
    CHECK(ballsLeft(m.table(), [](const BallState& x) { return x.group == BallGroup::Eight; }) == 1);
    CHECK_FALSE(m.needsCalledPocket());

    Hand hand;
    for (int i = 0; i < 400000 && m.phase() != TurnPhase::MatchOver; ++i) hand.step(m);
    CHECK(m.phase() == TurnPhase::MatchOver);
}

TEST_CASE("Story match: five reds, thirty behind", "[story][play]") {
    Bout b{.rival = Who::Dora, .skill = 0.2, .game = GameRulesetType::Snooker, .length = 1, .points = {0, 30}, .start = Start::FiveReds};
    const MatchConfig config = matchFor(b, b.skill, 7);
    MatchController m;
    m.resumeMatch(config, startOf(b, config));
    legal(m.table(), m.geometry());
    CHECK(ballsLeft(m.table(), [](const BallState& x) { return x.color == BallColor::Red; }) == 5);
    CHECK(ballsLeft(m.table(), [](const BallState&) { return true; }) == 12);
    CHECK((m.phase() == TurnPhase::Aiming && m.activePlayer() == 0 && m.rulesState().snooker.ballOn == BallOnType::Red));
    CHECK(m.rulesState().snooker.threeMissRuleEnabled); // As in any match
    CHECK(m.config().tableSize == TableSizeOption::WPBSA_12ft);
    const double pink = m.table().balls[kPinkId].pos.z, black = m.table().balls[kBlackId].pos.z;
    for (int id = 1; id <= 5; ++id) { // Between the pink and the black
        const Vec3 at = m.table().balls[static_cast<std::size_t>(id)].pos;
        CHECK((at.z < pink && at.z > black && std::abs(at.x) < 0.8 * m.geometry().spec().halfWidth()));
    }
    Hand hand;
    for (int i = 0; i < 900000 && m.phase() != TurnPhase::MatchOver; ++i) hand.step(m);
    CHECK(m.phase() == TurnPhase::MatchOver);
    CHECK(m.rulesState().scores[1] >= 30);
}

TEST_CASE("Story match: Restart rack goes back to the chapter's own start, the next rack is a normal one", "[story][play]") {
    Bout b = *boutAt(kLate);
    b.length = 7;
    const auto played = [](Bout bout) {
        auto m = std::make_unique<MatchController>();
        const MatchConfig config = matchFor(bout, bout.skill, 21);
        m->resumeMatch(config, startOf(bout, config));
        const MatchSnapshot start = m->snapshot();
        Hand hand;
        for (int shots = 0; shots < 3;) { // Three shots in
            const bool before = m->phase() == TurnPhase::Simulating;
            hand.step(*m);
            shots += before && m->phase() != TurnPhase::Simulating;
        }
        CHECK((m->table().cueBall().pos - start.table.cueBall().pos).length() > 0.0);
        restartRack(*m, bout);
        CHECK(m->framesWon() == start.framesWon);
        CHECK(m->phase() == start.rules.phase);
        CHECK(m->rulesState().scores == start.rules.scores);
        for (std::size_t i = 0; i < start.table.balls.size(); ++i) CHECK((m->table().balls[i].pos - start.table.balls[i].pos).length() == 0.0);
        // To the end of that rack and into the next
        for (int i = 0; i < 900000 && !isFrameEndPhase(m->phase()); ++i) hand.step(*m);
        REQUIRE(m->phase() == TurnPhase::FrameOver);
        const auto won = m->framesWon();
        CHECK(won[0] + won[1] == bout.racks[0] + bout.racks[1] + 1);
        m->startNextFrame();
        CHECK(m->rulesState().isBreakShot);
        CHECK(ballsLeft(m->table(), [](const BallState&) { return true; }) == 16);
        for (int i = 0; i < 2000 && m->phase() != TurnPhase::Simulating; ++i) hand.step(*m);
        while (m->phase() == TurnPhase::Simulating) m->update(1.0 / 60.0);
        restartRack(*m, bout); // The second rack from its own beginning
        CHECK(m->framesWon() == won);
        CHECK(m->rulesState().isBreakShot);
    };
    played(b);
    b.racks = {};
    b.start = Start::FourEach;
    played(b);
}

TEST_CASE("Story match: what the stars ask for", "[story][play]") {
    MatchController m;
    const Bout& b = *boutAt({0, 0});
    const MatchConfig config = matchFor(b, 0.0, 3);
    m.resumeMatch(config, startOf(b, config));
    moments::MatchStats stats;
    Watch w{{0, 0}, 0.0};
    CHECK_FALSE(w.result(m, stats).won);
    CHECK_FALSE(w.result(m, stats).third);
    // A frame without a foul, and then one with
    w.observe({.rackOver = true, .winner = 1}, stats);
    CHECK_FALSE(w.cleanFrame);
    w.observe({.rackOver = false, .winner = 0}, stats);
    CHECK_FALSE(w.cleanFrame);
    w.observe({.rackOver = true, .winner = 0}, stats);
    CHECK(w.cleanFrame);
}

TEST_CASE("Story match: a frame taken back takes its clean star with it", "[story][play]") {
    const auto over = [](int winner) { return moments::News{.rackOver = true, .winner = winner}; };
    moments::MatchStats before, foul;
    MatchController m; // Two at one table: a ball hardly touched is a foul on the break
    m.startMatch(MatchConfig{.ruleset = GameRulesetType::Snooker, .playMode = PlayMode::Local2Player});
    foul.observe(m);
    ShotInput soft{};
    soft.cueSpeed = 0.2;
    if (isPlacementPhase(m.phase())) Hand().step(m);
    REQUIRE(m.executeShot(soft));
    while (m.phase() == TurnPhase::Simulating) m.update(1.0 / 60.0), foul.observe(m);
    REQUIRE(foul.player(0).fouls == 1);

    Watch w{{0, 0}, 0.0};
    w.observe(over(1), foul); // Lost with a foul, taken back, and won without one
    w.restarted(before, true);
    w.observe(over(0), before);
    CHECK(w.cleanFrame);

    w = {{0, 0}, 0.0};
    w.observe(over(0), before); // Won without a foul, taken back, and won with one
    CHECK(w.cleanFrame);
    w.restarted(before, true);
    CHECK_FALSE(w.cleanFrame);
    w.observe(over(0), foul);
    CHECK_FALSE(w.cleanFrame);

    w = {{0, 0}, 0.0};
    w.observe(over(0), before); // The next frame, taken back in the middle, leaves the first alone
    w.restarted(before, false);
    CHECK(w.cleanFrame);
}

TEST_CASE("Story match: the limit on power holds however the cue is moved", "[story][play][stroke]") {
    const TableGeometry geom(tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, PocketSize::Standard));
    TableState table = geom.createHeyballRack();
    table.balls[kCueBallId].pos = {0.0, geom.spec().ballRadius, 0.7};
    const double top = geom.spec().maxCueSpeed;
    const auto shoot = [&](app::StrokeStyle style, double limit, bool pad) {
        app::AppSettings settings{};
        settings.stroke = style;
        input::StrokeController sc;
        sc.setPowerLimit(limit);
        sc.resetForNewTurn(0.0);
        double most = 0.0;
        const auto step = [&](const input::StrokeInput& in) {
            const auto r = sc.update(in, settings, table, geom, true, 1.0 / 60.0);
            most = std::max(most, sc.powerPreview());
            return r.shot;
        };
        std::optional<ShotInput> shot;
        step({});
        if (pad) {
            for (int i = 1; i <= 12; ++i) step({.pull = i / 12.0});
            for (int i = 1; i <= 2 && !shot; ++i) shot = step({.pull = 1.0, .push = i / 2.0});
        } else {
            step({.lmbPressed = true, .lmbDown = true});
            for (int i = 0; i < 30; ++i) step({.mouseDy = 40.0, .lmbDown = true});
            if (style == app::StrokeStyle::PullBackRelease) shot = step({.lmbReleased = true});
            for (int i = 0; i < 30 && !shot; ++i) shot = step({.mouseDy = -400.0, .lmbDown = true});
        }
        REQUIRE(shot);
        CHECK(most <= limit + 1e-9);
        return shot->cueSpeed / top;
    };
    for (const auto style : {app::StrokeStyle::PullBackRelease, app::StrokeStyle::VelocityPushThrough})
        for (const bool pad : {false, true}) {
            CAPTURE(static_cast<int>(style), pad);
            CHECK(shoot(style, 1.0, pad) == Approx(1.0)); // As before the stories
            for (const double limit : {0.35, 0.45, 0.6, 0.75}) CHECK(shoot(style, limit, pad) == Approx(limit));
        }
    RulesState r{};
    const Bout robin{.power = 0.8, .breakPower = 0.5};
    r.isBreakShot = true;
    CHECK(powerLimit(robin, r) == 0.5);
    r.isBreakShot = false;
    CHECK(powerLimit(robin, r) == 0.8);
}

TEST_CASE("Story match: a break at its limit is still a legal one", "[story][play]") {
    for (const Story& s : stories())
        for (const Chapter& c : s.chapters)
            for (const Option& o : c.options)
                for (const Bout& b : o.bouts) {
                    if (b.breakPower >= 1.0 || b.start != Start::Rack) continue;
                    CAPTURE(s.id, text::tr(c.title));
                    int fair = 0;
                    constexpr int kBreaks = 40;
                    for (int i = 0; i < kBreaks; ++i) {
                        MatchConfig config = matchFor(b, b.skill, 1000 + static_cast<uint64_t>(i));
                        config.playMode = PlayMode::Local2Player;
                        config.firstBreaker = 0;
                        MatchController m;
                        m.startMatch(config);
                        Hand hand(AIDifficulty::Medium, 50 + static_cast<uint64_t>(i));
                        while (m.phase() != TurnPhase::Simulating) hand.step(m, b.breakPower);
                        while (m.phase() == TurnPhase::Simulating) m.update(1.0 / 60.0);
                        fair += !m.rulesState().lastFoul.occurred && m.phase() != TurnPhase::BreakDecision;
                    }
                    CHECK(fair * 10 >= kBreaks * 9);
                }
}

TEST_CASE("Story: a score alone in five tries", "[story][play]") {
    const auto play = [](Solo& solo, MatchController& m, const std::function<double()>& wobble) {
        Hand hand(AIDifficulty::Pro);
        int setUps = 0;
        const auto begin = [&] { m.startMatch(Solo::match(1)); solo.begun(m); ++setUps; };
        begin();
        for (int i = 0; i < 900000; ++i) {
            const auto e = solo.observe(m, 1.0 / 60.0, false);
            if (e == Solo::Event::Finished) break;
            if (e == Solo::Event::SetUp) begin();
            if (solo.waiting()) continue;
            if (m.phase() == TurnPhase::Aiming) {
                auto plan = hand.ai.plan(m.ruleset(), m.physics(), m.rulesState(), m.table());
                plan.shot.aimYaw += wobble();
                REQUIRE(m.executeShot(plan.shot));
            } else {
                m.update(1.0 / 60.0);
            }
        }
        return setUps;
    };
    MatchController m;
    m.startMatch(Solo::match(1));
    legal(m.table(), m.geometry());
    Solo good(12, 200);
    play(good, m, [] { return 0.0; });
    CHECK((good.result().won && good.best() >= 12 && good.tries() < Solo::kTries));
    CHECK_FALSE(good.result().third);
    Solo hopeless(20, 30);
    CHECK(play(hopeless, m, [] { return 3.0; }) == Solo::kTries); // The wrong way
    CHECK((hopeless.finished() && hopeless.tries() == Solo::kTries && hopeless.waiting()));
    CHECK_FALSE((hopeless.result().won || hopeless.result().clean));
}

TEST_CASE("Story: a score alone is won with the ball that reaches it", "[story][play]") {
    Hand hand(AIDifficulty::Pro);
    MatchController m;
    m.startMatch(Solo::match(1));
    Solo solo(1, 200); // Any ball
    solo.begun(m);
    CHECK_FALSE((solo.reached() || solo.result().won));
    int told = 0;
    for (int i = 0; i < 200000 && !solo.finished(); ++i) {
        const auto e = solo.observe(m, 1.0 / 60.0, false);
        told += e == Solo::Event::Reached;
        if (e == Solo::Event::Reached) CHECK((!solo.finished() && !solo.waiting() && solo.reached() && solo.result().won)); // The visit goes on, and the chapter is safe
        if (e == Solo::Event::SetUp) m.startMatch(Solo::match(1)), solo.begun(m);
        if (solo.waiting()) continue;
        if (m.phase() == TurnPhase::Aiming) REQUIRE(m.executeShot(hand.ai.plan(m.ruleset(), m.physics(), m.rulesState(), m.table()).shot));
        else m.update(1.0 / 60.0);
    }
    CHECK(told == 1);
    CHECK(solo.result().won);
}

TEST_CASE("Story match: kept in a file of its own, with its rival and its start", "[story][play][saved]") {
    const Bout& b = *boutAt(kLate);
    const MatchConfig config = matchFor(b, 0.23, 77); // Made easier
    MatchController m;
    m.resumeMatch(config, startOf(b, config));
    Hand hand;
    moments::MatchStats stats;
    for (int i = 0; i < 3000; ++i) hand.step(m), stats.observe(m);
    while (m.phase() == TurnPhase::Simulating) m.update(1.0 / 60.0);
    moments::SavedMatch saved{m.config(), -1, m.standing(), stats, card::Watch{}, 30, Watch{kLate, 0.23, 1, true, true}};
    const std::string file = moments::packMatch(saved);
    const auto back = moments::unpackMatch(file);
    REQUIRE(back);
    REQUIRE(back->story);
    CHECK((back->story->at == kLate && back->story->skill == 0.23 && back->story->foulsBefore == 1 && back->story->cleanFrame && back->story->cleanBefore));
    CHECK((back->config.aiPersona && back->config.aiPersona->skill == 0.23 && back->config.aiPersona->style == AIStyle::Attacker));
    CHECK((back->chalk == 30 && back->at.framesWonBefore[1] >= 2));

    saved.config.bestOfFrames = 5; // Another match than the chapter has: a newer game may have changed it
    CHECK_FALSE(moments::unpackMatch(moments::packMatch(saved)));
    saved.config = m.config();
    saved.story->at.chapter = 0;
    CHECK_FALSE(moments::unpackMatch(moments::packMatch(saved)));
    saved.story.reset();
    const auto plain = moments::unpackMatch(moments::packMatch(saved));
    REQUIRE(plain);
    CHECK_FALSE(plain->story); // As the files of the game before the stories
    CHECK(moments::savedStoryMatchFile("x") != moments::savedMatchFile("x"));
}

TEST_CASE("Story: which match of a chapter comes next", "[story][play]") {
    Progress p;
    CHECK(nextMatch(p, 0, 3, 1) == At{0, 3, 1, 0});
    p.at(0, 3).choice = 1;
    p.at(0, 3).bout = 5; // More than it has
    CHECK(nextMatch(p, 0, 3, 1) == At{0, 3, 1, 0});
    CHECK(boutAt({0, 9, 0, 0}) == nullptr);
    CHECK(boutAt({9, 0, 0, 0}) == nullptr);
    CHECK(boutAt({0, 0, 1, 0}) == nullptr);
}

TEST_CASE("Story: from the path through scene, choice and match to the ending", "[story][telling]") {
    Progress p;
    Telling t(0, p);
    CHECK((t.page() == Page::Path && t.chosen() == 0));
    t.mark(p, 1);
    CHECK(t.chosen() == 0); // Not open yet
    const auto readOn = [&] {
        std::size_t lines = t.lines()->size();
        for (const Page page = t.page(); t.page() == page; t.next()) {
            REQUIRE(t.line() == &(*t.lines())[t.lines()->size() - lines]);
            --lines;
        }
        CHECK(lines == 0);
    };
    for (int c = 0; c < kChapters; ++c) {
        CAPTURE(c);
        CHECK(t.chosen() == c);
        t.play(p);
        CHECK(t.page() == Page::Scene);
        readOn();
        if (t.chapter().options.size() > 1) {
            CHECK(t.page() == Page::Choice);
            t.next();
            t.skip();
            CHECK(t.page() == Page::Choice); // Going on is no answer
            t.choose(1);
            CHECK(t.place().option == 1);
        }
        if (t.page() == Page::Before) readOn();
        CHECK(t.page() == Page::Card);
        t.skip();
        CHECK(t.page() == Page::Card);
        record(p, 0, c, t.place().option, {true, true, true});
        t.won();
        CHECK(t.page() == Page::After);
        if (c % 2 == 0) readOn();
        else t.skip();
        CHECK(t.page() == (c == kChapters - 1 ? Page::EndChoice : Page::Path));
    }
    t.choose(1);
    CHECK(t.page() == Page::EndScene);
    CHECK(end(p, 0, 1));
    readOn();
    CHECK(t.page() == Page::End);
    t.next();
    CHECK((t.page() == Page::Path && t.chosen() == kChapters - 1));
}

TEST_CASE("Story: closed anywhere, it goes on there", "[story][telling]") {
    Progress p;
    for (int c = 0; c < 3; ++c) record(p, 0, c, 0, {true, false, false});
    Telling t(0, p);
    REQUIRE(t.chosen() == 3);
    CHECK_FALSE(t.goesOn(p));
    t.play(p);
    t.next(), t.next();
    p.places[0] = t.place();
    auto kept = parseProgress(serializeProgress(p));
    REQUIRE(kept);
    CHECK(kept->places == p.places);
    Telling later(0, *kept);
    CHECK((later.page() == Page::Path && later.chosen() == 3 && later.goesOn(*kept)));
    later.goOn(*kept);
    CHECK((later.page() == Page::Scene && later.place().line == 2));
    later.toPath(*kept);
    later.mark(*kept, 0);
    CHECK_FALSE(later.goesOn(*kept)); // Another chapter starts from its scene

    // All won, but the end not chosen yet
    for (int c = 3; c < kChapters; ++c) record(p, 0, c, 0, {true, false, false});
    p.places[0] = {};
    Telling last(0, p);
    CHECK((last.chosen() == kChapters - 1 && last.goesOn(p)));
    last.goOn(p);
    CHECK(last.page() == Page::EndChoice);

    // In the scene of an ending, which counts only once it has been seen
    last.choose(1);
    last.next();
    REQUIRE((last.page() == Page::EndScene && last.place().line == 1 && !p.finished(0)));
    p.places[0] = last.place();
    kept = parseProgress(serializeProgress(p));
    REQUIRE(kept);
    CHECK(kept->places == p.places);

    // Places nobody can have been: only the place is forgotten
    for (const char* bad : {"four.left=5 1 0 0 0", "four.left=1 5 0 0 0", "four.left=1 1 0 99 0", "four.left=1 2 0 0 0", "four.left=1 7 0 0 0", "night.left=2 1 0 0 0"}) {
        const auto read = parseProgress(std::string("[stories]\nversion=1\n") + bad + "\n[end]\n");
        REQUIRE(read);
        CHECK(*read == Progress{});
    }
    CHECK_FALSE(parseProgress("[stories]\nversion=1\nfour.left=1 77 0 0 0\n[end]\n"));
}

TEST_CASE("Story: a key held or pressed twice does nothing on the next page", "[story][telling]") {
    using Does = Turning::Does;
    Turning k;
    const double dt = 1.0 / 60.0;
    k.turned();
    for (int i = 0; i < 200; ++i) CHECK(k.update(true, dt) == Does::Nothing); // Still held from before
    CHECK_FALSE(k.ready());
    k.update(false, dt);
    CHECK(k.ready());
    CHECK(k.update(true, dt) == Does::Next);
    int skips = 0;
    for (int i = 0; i < 200; ++i) skips += k.update(true, dt) == Does::Skip;
    CHECK(skips == 1);
    k.turned(); // The choice comes, the key still down
    CHECK(k.update(true, dt) == Does::Nothing);
    k.update(false, dt);
    k.update(true, dt); // Pressed once more at once
    CHECK_FALSE(k.ready());
    k.update(false, dt);
    for (int i = 0; i < 30; ++i) k.update(false, dt);
    CHECK(k.ready());
}

TEST_CASE("Story: before a match again, and the other ending", "[story][telling]") {
    Progress p;
    for (int c = 0; c < kChapters; ++c) p.at(0, c).won = true;
    Telling t(0, p);
    t.mark(p, 3);
    t.atCard(1);
    CHECK((t.page() == Page::Card && t.chosen() == 3 && t.place().option == 1));
    t.otherEnding();
    CHECK(t.page() == Page::Card); // Only from the end
    t = Telling(0, p);
    t.goOn(p);
    t.choose(0);
    t.skip();
    REQUIRE(t.page() == Page::End);
    t.otherEnding();
    CHECK(t.page() == Page::EndChoice);
}

// ------------------------------------------------------------------------------------------- every match, to its end
namespace {

void playedOut(std::size_t which) {
    const Story& s = stories().at(which);
    for (int c = 0; c < kChapters; ++c) {
        const Chapter& ch = s.chapters[static_cast<std::size_t>(c)];
        for (int o = 0; o < static_cast<int>(ch.options.size()); ++o)
            for (int b = 0; b < static_cast<int>(ch.options[static_cast<std::size_t>(o)].bouts.size()); ++b) {
                CAPTURE(s.id, c + 1, o, b);
                const At at{static_cast<int>(which), c, o, b};
                const Bout& bout = *boutAt(at);
                const MatchConfig config = matchFor(bout, bout.skill, 77 + static_cast<uint64_t>(c));
                MatchController m;
                m.resumeMatch(config, startOf(bout, config));
                Watch watch{.at = at, .skill = bout.skill};
                moments::MatchStats stats;
                Hand hand(AIDifficulty::Medium, 900 + static_cast<uint64_t>(c));
                bool shot = false;
                int steps = 0;
                for (; steps < 6000000 && m.phase() != TurnPhase::MatchOver; ++steps) {
                    const bool mine = !m.isAITurn() && m.phase() == TurnPhase::Aiming;
                    if (!shot && isFrameEndPhase(m.phase()) && !bout.rivalBreaks) FAIL("over before the player's first shot");
                    hand.step(m, powerLimit(bout, m.rulesState()));
                    shot = shot || (mine && m.phase() == TurnPhase::Simulating);
                    watch.observe(stats.observe(m), stats);
                }
                REQUIRE(m.phase() == TurnPhase::MatchOver);
                CHECK(watch.result(m, stats).won == (m.matchWinner() == 0));
            }
    }
}

} // namespace

TEST_CASE("Story played out: Four Tables", "[story][play][long]") { playedOut(0); }
TEST_CASE("Story played out: Night Shift", "[story][play][long]") { playedOut(1); }
TEST_CASE("Story played out: No Name", "[story][play][long]") { playedOut(2); }
TEST_CASE("Story played out: The Other Hand", "[story][play][long]") { playedOut(3); }
TEST_CASE("Story played out: New Rules", "[story][play][long]") { playedOut(4); }
TEST_CASE("Story played out: The Quiet Room", "[story][play][long]") { playedOut(5); }

TEST_CASE("Story match: one left unfinished on the smaller snooker table still opens", "[story][play]") {
    for (int s = 0; s < static_cast<int>(stories().size()); ++s)
        for (int c = 0; c < kChapters; ++c) {
            const Bout* b = boutAt({s, c, 0, 0});
            if (!b || b->game != GameRulesetType::Snooker) continue;
            Watch w;
            w.at = {s, c, 0, 0};
            w.skill = b->skill;
            MatchConfig m = matchFor(*b, b->skill, 5);
            CHECK(m.tableSize == TableSizeOption::WPBSA_12ft);
            m.tableSize = TableSizeOption::JoyQ8_9ft;
            CHECK(fits(w, m));
        }
}
