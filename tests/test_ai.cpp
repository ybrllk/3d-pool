// AI opponent: escaping snookers off the cushions.
#include <catch2/catch_test_macros.hpp>

#include "core/ai_player.hpp"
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
