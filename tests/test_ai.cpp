// AI opponent: escaping snookers off the cushions.
#include <catch2/catch_test_macros.hpp>

#include "core/ai_player.hpp"
#include "core/chinese_nineball_rules.hpp"
#include "core/match_controller.hpp"
#include "core/nineball_rules.hpp"
#include "core/physics_solver.hpp"
#include "core/ruleset.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace snooker;

namespace {

// A 9-ball position where no straight shot reaches the 1: the cue ball sits behind a wall of
// balls at a different place for every index.
struct Snooker {
    TableGeometry geom{TableSpec::joyQ8NineBall()};
    NineBallRules rules{geom};
    RulesState state{};
    TableState table{};

    explicit Snooker(int index) {
        rules.startFrame(state, table, 0, 7, false);
        state.isBreakShot = false;
        state.phase = TurnPhase::Aiming;
        const double R = geom.spec().ballRadius;
        const double x = -0.40 + 0.10 * (index % 9);
        const double z = 0.75 - 0.12 * (index % 5);
        for (auto& b : table.balls)
            if (b.id != kCueBallId) b.pocketed = true;
        auto put = [&](int id, Vec2 p) {
            table.balls[id].pocketed = false;
            pool::restoreToSlate(table.balls[id], p, R);
        };
        put(kCueBallId, {x, z});
        put(1, {-x * 0.8, -0.55 - 0.05 * (index % 4)}); // The ball on, far down the table
        // Five blockers across the line to it, a ball width apart
        const Vec2 cue{x, z};
        const Vec2 on{table.balls[1].pos.x, table.balls[1].pos.z};
        const Vec2 dir = (on - cue) / (on - cue).length();
        const Vec2 side{-dir.z, dir.x};
        for (int i = 0; i < 5; ++i) put(2 + i, cue + dir * 0.22 + side * ((i - 2) * 2.02 * R));
    }

    int firstHit(const ShotInput& shot) const {
        PhysicsSolver physics(geom);
        TableState t = table;
        return physics.simulateShotToRest(t, shot).firstHitBallId;
    }

    bool directlyBlocked() const {
        const Vec2 d{table.balls[1].pos.x - table.balls[0].pos.x, table.balls[1].pos.z - table.balls[0].pos.z};
        const double yaw = std::atan2(d.x, -d.z), half = std::asin(2.0 * geom.spec().ballRadius / d.length());
        for (int k = -4; k <= 4; ++k) {
            ShotInput s{};
            s.aimYaw = yaw + half * k / 4.0;
            s.cueSpeed = 3.0;
            if (firstHit(s) == 1) return false;
        }
        return true;
    }
};

int escapes(AIDifficulty level, int positions) {
    int hit = 0;
    for (int i = 0; i < positions; ++i) {
        const Snooker p(i);
        PhysicsSolver physics(p.geom);
        AIPlayer ai;
        ai.configure(level, 100 + static_cast<uint64_t>(i));
        if (p.firstHit(ai.planShot(p.rules, physics, p.state, p.table)) == 1) ++hit;
    }
    return hit;
}

} // namespace

TEST_CASE("AI escapes a snooker off the cushions, better at higher levels", "[ai][kick]") {
    constexpr int kPositions = 12;
    for (int i = 0; i < kPositions; ++i) {
        CAPTURE(i);
        REQUIRE(Snooker(i).directlyBlocked());
    }
    const int easy = escapes(AIDifficulty::Easy, kPositions);
    const int medium = escapes(AIDifficulty::Medium, kPositions);
    const int pro = escapes(AIDifficulty::Pro, kPositions);
    CAPTURE(easy, medium, pro);
    CHECK(pro >= 10);
    CHECK(medium >= 6);
    CHECK(easy <= medium);
    CHECK(medium <= pro);
}

TEST_CASE("AI plays a direct shot whenever it can see the ball on", "[ai][kick]") {
    // Two balls left and mostly no easy pot: the choice is a safety, never a needless kick.
    int kicks = 0;
    for (int i = 0; i < 40; ++i) {
        Snooker p(0);
        const double R = p.geom.spec().ballRadius;
        for (auto& b : p.table.balls) b.pocketed = true;
        const Vec2 cue{-0.5 + 0.13 * (i % 8), 1.0 - 0.45 * (i % 5)};
        const Vec2 on{0.52 - 0.17 * (i % 7), -1.1 + 0.37 * (i % 6)};
        if ((cue - on).length() < 0.2) continue;
        p.table.balls[0].pocketed = p.table.balls[1].pocketed = false;
        pool::restoreToSlate(p.table.cueBall(), cue, R);
        pool::restoreToSlate(p.table.balls[1], on, R);
        PhysicsSolver physics(p.geom);
        AIPlayer ai;
        ai.configure(AIDifficulty::Pro, 40 + static_cast<uint64_t>(i));
        const ShotInput s = ai.planShot(p.rules, physics, p.state, p.table);
        const Vec2 d = on - cue;
        const double off = std::remainder(s.aimYaw - std::atan2(d.x, -d.z), 2.0 * 3.14159265358979323846);
        if (std::abs(off) > std::asin(2.0 * R / d.length()) + 0.02) ++kicks;
    }
    CHECK(kicks == 0);
}

TEST_CASE("AI escapes a snooker in the snooker game too", "[ai][kick]") {
    // One red behind a wall of colours, played on the 9-ft table
    const TableGeometry geom(TableSpec::joyQ8Snooker());
    const auto rules = makeRuleset(GameRulesetType::Snooker, geom);
    RulesState state{};
    TableState table{};
    rules->startFrame(state, table, 0, 7, false);
    state.isBreakShot = false;
    state.phase = TurnPhase::Aiming;
    const double R = geom.spec().ballRadius;
    const int red = rules->legalTargets(state, table).front();
    int colour = 0;
    for (auto& b : table.balls) {
        if (b.id == kCueBallId || b.id == red || !b.inTable) continue;
        if (b.color == BallColor::Red) b.pocketed = true;
        else pool::restoreToSlate(b, {(colour++ - 2.5) * 2.02 * R, 0.30}, R);
    }
    REQUIRE(colour == 6);
    pool::restoreToSlate(table.cueBall(), {0.0, 0.50}, R);
    pool::restoreToSlate(table.balls[red], {0.0, -0.60}, R);
    PhysicsSolver physics(geom);
    AIPlayer ai;
    ai.configure(AIDifficulty::Pro, 9);
    const ShotInput s = ai.planShot(*rules, physics, state, table);
    CHECK(physics.simulateShotToRest(table, s).firstHitBallId == red);
}

TEST_CASE("AI kick shots are the same for the same seed", "[ai][kick]") {
    const Snooker p(3);
    PhysicsSolver physics(p.geom);
    AIPlayer a, b;
    a.configure(AIDifficulty::Pro, 5);
    b.configure(AIDifficulty::Pro, 5);
    const ShotInput sa = a.planShot(p.rules, physics, p.state, p.table);
    const ShotInput sb = b.planShot(p.rules, physics, p.state, p.table);
    CHECK(sa.aimYaw == sb.aimYaw);
    CHECK(sa.cueSpeed == sb.cueSpeed);
}

TEST_CASE("AI with ball in hand pots a ball hanging in a pocket's mouth", "[ai][pot]") {
    // Once made both players trade fouls forever: with the 8 this deep in the jaws no pot was seen.
    for (const PocketSize size : {PocketSize::Standard, PocketSize::Club, PocketSize::Pro}) {
        const TableGeometry geom(tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, size));
        const auto rules = makeRuleset(GameRulesetType::Heyball, geom);
        const PhysicsSolver physics(geom);
        const double R = geom.spec().ballRadius;
        for (const auto& pocket : geom.pockets()) {
            for (const double depth : {-0.6, 0.0, 0.3, 0.5, 0.7}) { // Ball centre past the mouth line, in radii
                const Vec2 at = pocket.mouthCenter + pocket.outwardDir * (depth * R);
                if ((at - pocket.dropCenter).length() < pocket.dropRadius + 0.1 * R) continue; // Would have dropped
                CAPTURE(pocketSizeName(size), pocket.index, depth);
                RulesState state{};
                TableState table{};
                rules->startFrame(state, table, 0, 7, false);
                state.isBreakShot = state.tableOpen = false;
                state.playerGroup = {BallGroup::Solid, BallGroup::Stripe};
                state.phase = TurnPhase::BallInHandAnywhere;
                for (auto& b : table.balls)
                    if (b.id != kCueBallId && b.group != BallGroup::Eight) b.pocketed = true;
                for (auto& b : table.balls)
                    if (b.group == BallGroup::Eight) pool::restoreToSlate(b, at, R);
                AIPlayer ai;
                ai.configure(AIDifficulty::Medium, 3);
                pool::restoreToSlate(table.cueBall(), ai.planCuePlacement(*rules, state, table), R);
                state.phase = TurnPhase::Aiming;
                rules->onControllerEdit(state, table);
                int called = -1;
                ai.planShot(*rules, physics, state, table, &called);
                CHECK(called == pocket.index);
            }
        }
    }
}

// ------------------------------------------------------------------ Chinese 9-ball
namespace {

struct ChineseRack {
    TableGeometry geom{tableSpecFor(GameRulesetType::ChineseNineBall, TableSizeOption::JoyQ8_9ft, PocketSize::Standard)};
    ChineseNineBallRules rules{geom};
    PhysicsSolver physics{geom};
    RulesState s{};
    TableState t{};

    ChineseRack() {
        rules.startFrame(s, t, 0, 7, false);
        s.isBreakShot = false;
        s.phase = TurnPhase::Aiming;
        s.targetPoints = 100;
        for (auto& b : t.balls)
            if (b.id != kCueBallId) b.pocketed = true;
    }
    void put(int id, Vec2 p) { pool::restoreToSlate(t.balls[static_cast<std::size_t>(id)], p, geom.spec().ballRadius); }
    // The 9 stands at the right foot corner with the 1 in line behind it. From the cue ball the 1
    // sends the 9 in, or goes into the left foot corner itself. `extra` more balls stand clear.
    void earlyNine(int extra) {
        put(kCueBallId, {0.45, -0.60});
        put(1, {0.36, -0.99});
        put(9, {0.53, -1.16});
        const Vec2 spots[] = {{-0.45, 0.1}, {-0.45, 0.4}, {-0.45, 0.7}, {0.45, 0.4}, {0.45, 0.7}, {0.0, 0.9}};
        for (int i = 0; i < extra; ++i) put(2 + i, spots[i]);
    }
    // Does this player go for the 9 with the shot it chooses? Played without its execution error.
    bool takesTheNine(AIDifficulty level) {
        AIPlayer ai;
        ai.configure(level, 3);
        const ShotInput shot = ai.planShot(rules, physics, s, t);
        TableState after = t;
        const ShotTelemetry tel = physics.simulateShotToRest(after, shot);
        return std::find(tel.pocketedBallIds.begin(), tel.pocketedBallIds.end(), 9) != tel.pocketedBallIds.end();
    }
};

} // namespace

TEST_CASE("AI after a weak Chinese 9-ball break: plays a good table, breaks again on a bad one", "[ai][chinese9]") {
    ChineseRack r;
    AIPlayer ai;
    r.s.phase = TurnPhase::BreakDecision;
    r.s.activePlayer = 1;
    const auto bit = [](BreakChoice c) { return uint32_t{1} << static_cast<int>(c); };
    const uint32_t again = bit(BreakChoice::Rebreak) | bit(BreakChoice::MakeBreakerRebreak);
    r.s.breakChoices = again | bit(BreakChoice::Play) | bit(BreakChoice::MakeBreakerPlay);
    r.put(kCueBallId, {0.45, -0.95});
    r.put(1, {0.55, -1.13}); // At the corner
    r.put(9, {0.0, 0.0});
    CHECK(ai.chooseBreakChoice(r.rules, r.s, r.t) == BreakChoice::Play);
    // The 1 on the head cushion's middle, behind a wall
    r.put(kCueBallId, {0.0, -0.9});
    r.put(1, {0.0, 1.235});
    r.put(2, {0.0, 1.17});
    r.put(3, {0.058, 1.19});
    r.put(4, {-0.058, 1.19});
    CHECK(ai.chooseBreakChoice(r.rules, r.s, r.t) == BreakChoice::Rebreak);
    r.s.weakBreaks = 1;
    r.s.reracks = 1; // A missed rack broken again is not a weak break
    CHECK(ai.chooseBreakChoice(r.rules, r.s, r.t) == BreakChoice::Rebreak);
    r.s.weakBreaks = 2; // A second time in the same rack: play on, so a rack always ends
    CHECK(ai.chooseBreakChoice(r.rules, r.s, r.t) == BreakChoice::Play);
    // Only what is on offer
    r.s.breakChoices = again;
    CHECK(ai.chooseBreakChoice(r.rules, r.s, r.t) == BreakChoice::Rebreak);
}

TEST_CASE("AI takes an early 9 unless clearing the table pays more", "[ai][chinese9]") {
    AIPlayer pro, easy;
    pro.configure(AIDifficulty::Pro, 1);
    easy.configure(AIDifficulty::Easy, 1);
    ChineseRack r;
    CHECK(pro.clearChance(r.geom.spec(), 2) > easy.clearChance(r.geom.spec(), 2));
    CHECK(pro.clearChance(r.geom.spec(), 2) > pro.clearChance(r.geom.spec(), 6));

    r.earlyNine(6);
    r.s.goldRun = true; // Now it is worth 7, clearing eight balls 10
    CHECK(r.takesTheNine(AIDifficulty::Easy));
    CHECK(r.takesTheNine(AIDifficulty::Pro));

    ChineseRack two;
    two.earlyNine(0);
    two.s.goldRun = true; // The 1 and the 9 left: pot them in turn for 10
    CHECK_FALSE(two.takesTheNine(AIDifficulty::Pro));
    two.s.carriedPoints = {93, 0}; // 7 wins the match
    CHECK(two.takesTheNine(AIDifficulty::Pro));
}

TEST_CASE("AI plays whole Chinese 9-ball matches to the target", "[ai][chinese9][duel]") {
    for (const AIDifficulty level : {AIDifficulty::Easy, AIDifficulty::Medium, AIDifficulty::Pro}) {
        const TableGeometry geom(tableSpecFor(GameRulesetType::ChineseNineBall, TableSizeOption::JoyQ8_9ft, PocketSize::Standard));
        const PhysicsSolver physics(geom);
        const auto rules = makeRuleset(GameRulesetType::ChineseNineBall, geom);
        AIPlayer ai[2];
        ai[0].configure(level, 5);
        ai[1].configure(level, 6);
        int points[2] = {0, 0}, breaker = 0, rack = 0;
        for (; rack < 40 && std::max(points[0], points[1]) < 20; ++rack) {
            RulesState s{};
            TableState t{};
            rules->startFrame(s, t, breaker, 100 + static_cast<uint64_t>(rack), false);
            int turn = 0;
            for (; turn < 300 && !isFrameEndPhase(s.phase); ++turn) {
                const int me = s.activePlayer;
                if (isPlacementPhase(s.phase)) {
                    const Vec2 p = ai[me].planCuePlacement(*rules, s, t);
                    if (s.phase == TurnPhase::BallInHandBehindHeadString) REQUIRE(geom.isBehindHeadString(p));
                    pool::restoreToSlate(t.cueBall(), p, geom.spec().ballRadius);
                    s.phase = TurnPhase::Aiming;
                } else if (s.phase == TurnPhase::BreakDecision) {
                    const BreakChoice c = ai[me].chooseBreakChoice(*rules, s, t);
                    REQUIRE((s.breakChoices & (uint32_t{1} << static_cast<int>(c))) != 0);
                    rules->applyBreakChoice(s, t, c);
                } else {
                    const ShotInput shot = ai[me].planShot(*rules, physics, s, t);
                    rules->prepareShot(s, t);
                    rules->evaluateShot(s, t, physics.simulateShotToRest(t, shot));
                }
            }
            CAPTURE(static_cast<int>(level), rack, turn);
            REQUIRE(s.frameWinner >= 0);
            CHECK(s.reracks <= 6);
            for (int p = 0; p < 2; ++p) points[p] += s.rackPoints[static_cast<std::size_t>(p)];
            breaker = rules->nextBreaker(breaker, s.frameWinner);
        }
        CHECK(std::max(points[0], points[1]) >= 20);
    }
}
