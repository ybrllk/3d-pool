// The lag for the break: which rolls count, who wins it, and that better players roll it closer.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/app_settings.hpp"
#include "app/moments/saved_match.hpp"
#include "app/settings_io.hpp"
#include "app/text/strings.hpp"
#include "app/ui/lag_model.hpp"
#include "core/lag_rules.hpp"

#include <cmath>

using namespace snooker;
using Catch::Approx;

namespace {

MatchConfig match(PlayMode play = PlayMode::Local2Player, GameRulesetType mode = GameRulesetType::Heyball) {
    MatchConfig c{};
    c.ruleset = mode;
    c.playMode = play;
    c.pockets = PocketSize::Standard;
    c.shotClockEnabled = true;
    c.bestOfFrames = 5;
    return c;
}

void roll(MatchController& mc, double speed, double yaw = 0.0) {
    ShotInput s{};
    s.cueSpeed = speed;
    s.aimYaw = yaw;
    REQUIRE(mc.executeShot(s));
    while (mc.phase() == TurnPhase::Simulating) mc.update(1.0 / 60.0);
}

double perfect(const MatchController& mc) { return mc.ruleset().onlyShot(mc.physics(), mc.table())->cueSpeed; }

} // namespace

TEST_CASE("Lag: the nearer ball breaks", "[lag]") {
    for (const GameRulesetType mode : {GameRulesetType::Heyball, GameRulesetType::NineBall, GameRulesetType::ChineseNineBall, GameRulesetType::AmericanEightBall}) {
        MatchController mc;
        mc.startMatch(lagFor(match(PlayMode::Local2Player, mode)));
        const double best = perfect(mc);
        CHECK(mc.phase() == TurnPhase::Aiming);
        CHECK(mc.activePlayer() == 0);
        CHECK_FALSE(mc.shotClock().enabled);
        const Vec3 left = mc.table().cueBall().pos, right = mc.table().balls[1].pos;
        CHECK(left.x == Approx(-right.x));
        CHECK(left.z == Approx(mc.geometry().spec().headStringZ));

        roll(mc, 0.97 * best);
        REQUIRE(mc.phase() == TurnPhase::Aiming);
        CHECK(mc.activePlayer() == 1);
        const double first = mc.rulesState().lagGap[0];
        CHECK(first > 0.02);
        CHECK(first < 0.6);
        // The first ball lies where it stopped, and the other player has theirs in the other half
        CHECK(mc.table().balls[1].pos.z == Approx(mc.geometry().spec().halfLength() - mc.geometry().spec().ballRadius - first));
        CHECK(mc.table().balls[1].pos.x == Approx(left.x).margin(1e-3));
        CHECK(mc.table().cueBall().pos.x == Approx(right.x));

        roll(mc, 0.995 * best);
        CHECK(mc.phase() == TurnPhase::MatchOver);
        CHECK(mc.rulesState().lagGap[1] < first);
        CHECK(mc.matchWinner() == 1);

        mc.startMatch(lagFor(match(PlayMode::Local2Player, mode)));
        roll(mc, 0.995 * best);
        roll(mc, 0.97 * best);
        CHECK(mc.matchWinner() == 0);
    }
}

TEST_CASE("Lag: a ball that comes off the head cushion counts from where it stops", "[lag]") {
    MatchController mc;
    mc.startMatch(lagFor(match()));
    const double best = perfect(mc);
    roll(mc, 1.02 * best);
    CHECK(mc.rulesState().lagGap[0] > 0.0);
    CHECK(mc.rulesState().lagGap[0] < 0.4);
}

TEST_CASE("Lag: what is no good loses to anything that is", "[lag]") {
    const auto gapOf = [](double times, double yaw) {
        MatchController mc;
        mc.startMatch(lagFor(match()));
        roll(mc, times * perfect(mc), yaw);
        const double gap = mc.rulesState().lagGap[0];
        roll(mc, 0.85 * perfect(mc)); // Short, but good
        CHECK(mc.matchWinner() == (gap == LagRules::kNoGood ? 1 : 0));
        return gap;
    };
    CHECK(gapOf(0.35, 0.0) == LagRules::kNoGood);  // Never got there
    CHECK(gapOf(2.6, 0.0) == LagRules::kNoGood);   // Up there twice
    CHECK(gapOf(1.0, -0.2) == LagRules::kNoGood);  // Off the side cushion
    CHECK(gapOf(1.0, 0.25) == LagRules::kNoGood);  // Into the other half
    CHECK(gapOf(1.0, 0.01) >= 0.0);                // Near enough to straight
}

TEST_CASE("Lag: no perfect score from a pocket's mouth or from playing it backwards", "[lag]") {
    const auto play = [](double speed, double yaw) {
        MatchController mc;
        mc.startMatch(lagFor(match()));
        roll(mc, speed, yaw);
        const TableSpec& s = mc.geometry().spec();
        const Vec3 at = mc.table().balls[1].pos; // Where player 1's ball lies now
        CAPTURE(at.x, at.z, s.halfLength() - s.ballRadius);
        CHECK(mc.rulesState().lagGap[0] == LagRules::kNoGood);
    };
    play(1.510, -0.06);                  // Stops in the head corner, past the line of the cushion
    play(2.390, 3.14159265358979323846); // Near cushion first, then up the table and back
    play(1.507, 3.14159265358979323846);
    play(1.507, 0.1);                    // Drifts into the other half without touching a side
}

TEST_CASE("Lag: every table, and what the events alone decide", "[lag]") {
    for (const TableSizeOption size : {TableSizeOption::JoyQ8_9ft, TableSizeOption::WPBSA_12ft})
        for (const PocketSize pockets : {PocketSize::Pro, PocketSize::Club, PocketSize::Standard}) {
            MatchConfig c = match(PlayMode::Local2Player, GameRulesetType::Snooker);
            c.tableSize = size;
            c.pockets = pockets;
            MatchController mc;
            mc.startMatch(lagFor(c));
            const double best = perfect(mc);
            roll(mc, best);
            CHECK(mc.rulesState().lagGap[0] >= 0.0);
            CHECK(mc.rulesState().lagGap[0] < 0.01);
            roll(mc, 0.98 * best);
            CHECK(mc.matchWinner() == 0);
        }

    const TableGeometry g(tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, PocketSize::Standard));
    BallState ball = lagTable(g).cueBall();
    ball.pos.z = 1.1;
    ShotTelemetry t{};
    t.events.push_back({ImpactType::BallCushion, 1.0, 0, -1, 0.1, {ball.pos.x, 0.0, -1.24}});
    CHECK(lagGap(g, ball, t, ball.pos.x) == Approx(1.27 - g.spec().ballRadius - 1.1));
    for (const ImpactType bad : {ImpactType::BallJaw, ImpactType::BallBall}) {
        ShotTelemetry u = t;
        u.events.push_back({bad, 2.0, 0, 1, 0.1, {ball.pos.x, 0.0, 1.0}});
        CHECK(lagGap(g, ball, u, ball.pos.x) == LagRules::kNoGood);
    }
    ShotTelemetry off = t;
    off.ballOffTable = true;
    CHECK(lagGap(g, ball, off, ball.pos.x) == LagRules::kNoGood);
}

TEST_CASE("Lag: with nobody good, both go again from the start", "[lag]") {
    MatchController mc;
    mc.startMatch(lagFor(match()));
    const TableState start = mc.table();
    roll(mc, 0.6);
    roll(mc, 0.6);
    CHECK(mc.phase() == TurnPhase::Aiming);
    CHECK(mc.activePlayer() == 0);
    CHECK(mc.rulesState().reracks == 1);
    CHECK(mc.rulesState().lagGap[0] == LagRules::kNotPlayed);
    for (std::size_t i = 0; i < 2; ++i) {
        CHECK(mc.table().balls[i].pos.x == start.balls[i].pos.x);
        CHECK(mc.table().balls[i].pos.z == start.balls[i].pos.z);
        CHECK(mc.table().balls[i].inTable);
    }
    const double best = perfect(mc);
    roll(mc, 0.9 * best);
    roll(mc, 0.9 * best); // Dead level
    CHECK(mc.rulesState().reracks == 2);
    roll(mc, best, 0.25); // Crosses over and is cleared away
    CHECK(mc.activePlayer() == 1);
    CHECK_FALSE(mc.table().balls[1].inTable);
    roll(mc, 0.9 * best);
    CHECK(mc.matchWinner() == 1);
}

TEST_CASE("Lag: the better the computer, the closer it rolls", "[lag][ai]") {
    std::array<double, 3> mean{};
    for (std::size_t level = 0; level < 3; ++level) {
        int good = 0;
        for (uint64_t seed = 1; seed <= 24; ++seed) {
            MatchConfig c = match(PlayMode::VsAI);
            c.aiDifficulty = static_cast<AIDifficulty>(level);
            c.rngSeed = seed;
            MatchController mc;
            mc.startMatch(lagFor(c));
            roll(mc, 0.9 * 1.6);
            for (int i = 0; i < 60 * 60 && mc.phase() != TurnPhase::MatchOver && mc.rulesState().reracks == 0; ++i) mc.update(1.0 / 60.0);
            const double gap = mc.rulesState().lagGap[1];
            if (gap >= 0.0) mean[level] += gap, ++good;
        }
        CAPTURE(level, good);
        CHECK(good >= 20);
        mean[level] /= good;
    }
    INFO("mean gap (m): " << mean[0] << " " << mean[1] << " " << mean[2]);
    CHECK(mean[0] > mean[1]);
    CHECK(mean[1] > mean[2]);
    CHECK(mean[2] < 0.15);
    CHECK(mean[0] < 0.8);
}

TEST_CASE("Lag: it leaves the match alone, and is never kept as one", "[lag][saved]") {
    MatchConfig c = match(PlayMode::VsAI, GameRulesetType::ChineseNineBall);
    c.targetPoints = 50;
    c.rngSeed = 77;
    MatchController mc;
    mc.startMatch(lagFor(c));
    CHECK_FALSE(moments::canKeep(mc));
    roll(mc, perfect(mc));
    CHECK_FALSE(moments::canKeep(mc));

    c.firstBreaker = 1;
    mc.startMatch(c); // The match after it, on the same table
    CHECK(moments::canKeep(mc));
    CHECK(mc.rulesState().breaker == 1);
    CHECK(mc.isAITurn());
    CHECK(mc.shotClock().enabled);
    CHECK(mc.rulesState().targetPoints == 50);
}

TEST_CASE("Lag: a computer breaks at pool and leaves the break-off at snooker", "[lag]") {
    CHECK(computerBreaks(match(PlayMode::VsAI, GameRulesetType::Heyball)));
    CHECK(computerBreaks(match(PlayMode::VsAI, GameRulesetType::ChineseNineBall)));
    CHECK_FALSE(computerBreaks(match(PlayMode::VsAI, GameRulesetType::Snooker)));
}

TEST_CASE("Lag: what the card and the result say", "[lag][ui]") {
    text::setLanguage(text::Language::English);
    const ui::PlayerNames names{"You", "Rival"};
    RulesState r{};
    r.phase = TurnPhase::Aiming;
    ui::TrainingCard card = ui::lagCard(r, names);
    CHECK(card.counter == "You to play");
    CHECK_FALSE(card.skip.empty()); // The coin
    r.phase = TurnPhase::Simulating;
    CHECK(ui::lagCard(r, names).skip.empty()); // The first ball is on its way
    r.phase = TurnPhase::Aiming;
    const RulesState before = r;
    r.lagGap[0] = 0.0624;
    r.activePlayer = 1;
    CHECK(ui::lagNews(before, r, names) == "You: 6.2 cm");
    card = ui::lagCard(r, names);
    CHECK(card.counter == "Rival to play");
    CHECK(card.text.find("6.2 cm") != std::string::npos);
    CHECK(card.skip.empty()); // Too late for it
    CHECK(ui::lagDistance(0.0997) == "10 cm");
    CHECK(ui::lagDistance(LagRules::kNoGood) == "No good");
    CHECK(ui::lagDistance(LagRules::kNotPlayed).empty());

    RulesState again{};
    again.reracks = 1;
    again.phase = TurnPhase::Aiming;
    CHECK_FALSE(ui::coinOnOffer(again)); // The lag has begun
    CHECK(ui::lagNews(r, again, names) == "Nothing in it. Both play again.");

    r.lagGap[1] = LagRules::kNoGood;
    r.frameWinner = 0;
    r.phase = TurnPhase::MatchOver;
    CHECK(ui::lagCard(r, names).counter == "You win the lag");
    ui::LagResult out = ui::lagResult(r, names, false, true);
    CHECK(out.headline == "You win the lag");
    CHECK(out.chooses);
    CHECK(out.distances[1] == "No good");
    r.frameWinner = 1;
    out = ui::lagResult(r, names, true, true);
    CHECK_FALSE(out.chooses);
    CHECK(out.breaker == 1);
    CHECK(out.decision == "Rival chooses to break");
    out = ui::lagResult(r, names, true, false);
    CHECK(out.breaker == 0);
    CHECK(out.decision == "Rival asks you to break");
}

TEST_CASE("Lag: the setting is kept", "[lag][settings]") {
    app::AppSettings s{};
    CHECK(s.lag);
    s.lag = false;
    CHECK_FALSE(app::parseSettings(app::serializeSettings(s)).lag);
}
