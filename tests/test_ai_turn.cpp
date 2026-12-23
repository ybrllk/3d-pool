// The computer's turn as the player watches it: its timing, its cue, the camera and the words.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/input/fast_forward.hpp"
#include "app/input/camera_rig.hpp"
#include "app/text/strings.hpp"
#include "app/ui/hud_layout.hpp"
#include "core/ai_stroke.hpp"
#include "core/match_controller.hpp"
#include "core/miscue.hpp"
#include "core/nineball_rules.hpp"
#include "core/snooker_ruleset.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>
#include <random>

using namespace snooker;
using Catch::Approx;

namespace {

StrokeManner mannerOf(AIStyle style) {
    AIPlayer ai;
    ai.configure(0.6, style, 1);
    return ai.profile().manner;
}

double seconds(AIStyle style, double ease) { return AIStroke::plan(mannerOf(style), ease, 0.4, 1e9).total(); }

// A 9-ball table with the ball on far away behind a wall of balls close to the cue ball.
struct Blocked {
    TableGeometry geom;
    RulesState state{};
    TableState table{};

    Blocked(const TableSpec& spec, const IRuleset& rules) : geom(spec) {
        rules.startFrame(state, table, 0, 7, false);
        state.isBreakShot = false;
        state.phase = TurnPhase::Aiming;
        for (auto& b : table.balls)
            if (b.id != kCueBallId) b.pocketed = true;
        put(kCueBallId, {0.05, 0.55});
    }
    void put(int id, Vec2 p) {
        auto& b = table.balls[static_cast<std::size_t>(id)];
        b.pocketed = false;
        pool::restoreToSlate(b, p, geom.spec().ballRadius);
    }
};

// One full turn of the computer from a match against it, watched frame by frame.
struct Watched {
    MatchController mc;
    explicit Watched(AIStyle style, bool clock = false, double limit = 45.0) {
        MatchConfig c{};
        c.playMode = PlayMode::VsAI;
        c.aiPersona = AIPersona{0.6, style};
        c.shotClockEnabled = clock;
        c.shotClockSeconds = limit;
        mc.startMatch(c);
        // The player's break fails to reach four cushions, so the computer is at the table
        if (isPlacementPhase(mc.phase())) REQUIRE(mc.confirmCueBallPlacement());
        ShotInput soft{};
        soft.cueSpeed = 1.0;
        REQUIRE(mc.executeShot(soft));
        for (int i = 0; i < 60 * 40 && mc.phase() == TurnPhase::Simulating; ++i) mc.update(1.0 / 60.0);
        for (int i = 0; i < 60 * 5 && mc.phase() != TurnPhase::Aiming; ++i) mc.update(1.0 / 60.0);
        REQUIRE(mc.isAITurn());
        REQUIRE(mc.phase() == TurnPhase::Aiming);
    }
};

} // namespace

TEST_CASE("A computer's stroke: the cue comes out, practises, draws back and hits", "[ai][turn]") {
    const AIStroke s = AIStroke::plan({2.5, 5.5, 2, 0.5}, 0.5, 0.4, 1e9);
    CHECK(s.total() == Approx(4.0));
    CHECK(s.study >= AIStroke::kMinStudy);
    CHECK_FALSE(s.cueOut(s.study - 0.01));
    CHECK(s.cueOut(s.study));
    CHECK(s.gapAt(s.study) > 0.15);                                       // Comes in from behind
    CHECK(s.gapAt(s.study + s.approach) == Approx(AIStroke::kAddress));   // At the ball
    CHECK(s.gapAt(s.backswingStart()) == Approx(AIStroke::kAddress));
    CHECK(s.gapAt(s.backswingStart() + s.backswing) == Approx(s.depth));
    CHECK(s.gapAt(s.total()) == Approx(0.0).margin(1e-9));                // On the ball as it is hit
    int turns = 0;
    double last = s.gapAt(s.study + s.approach), dir = 1.0;
    for (double t = s.study + s.approach; t < s.backswingStart(); t += 0.005) {
        const double g = s.gapAt(t);
        CHECK(g >= AIStroke::kAddress - 1e-9); // A practice stroke never touches the ball
        CHECK(g < s.depth);
        if ((g - last) * dir < -1e-9) dir = -dir, ++turns;
        last = g;
    }
    CHECK(turns == 3); // Out, back, out, back
    // No jumps anywhere the cue is out
    for (double t = s.study; t + 0.001 < s.total(); t += 0.001) CHECK(std::abs(s.gapAt(t + 0.001) - s.gapAt(t)) < 0.01);
    CHECK(s.drawnAt(s.backswingStart()) == 0.0);
    CHECK(s.drawnAt(s.total()) == 1.0);
    CHECK(AIStroke::plan({}, 0.5, 1.0, 1e9).depth > AIStroke::plan({}, 0.5, 0.1, 1e9).depth + 0.1); // Harder shots draw further
}

TEST_CASE("Every style takes longer over a hard shot, at its own pace", "[ai][turn]") {
    for (int i = 0; i <= static_cast<int>(AIStyle::Gambler); ++i) {
        const auto style = static_cast<AIStyle>(i);
        CAPTURE(i);
        CHECK(seconds(style, 1.0) >= 2.0 - 1e-9);
        CHECK(seconds(style, 1.0) <= 4.0 + 1e-9);
        CHECK(seconds(style, 0.0) >= 4.0 - 1e-9);
        CHECK(seconds(style, 0.0) <= 8.0 + 1e-9);
        CHECK(seconds(style, 0.0) > seconds(style, 0.5));
        CHECK(seconds(style, 0.5) > seconds(style, 1.0));
        CHECK(seconds(style, 0.5) >= seconds(AIStyle::Attacker, 0.5));
        CHECK(seconds(style, 0.5) <= seconds(AIStyle::SafetyPlayer, 0.5));
    }
    CHECK(mannerOf(AIStyle::Attacker).practiceStrokes == 1);
    CHECK(mannerOf(AIStyle::SafetyPlayer).practiceStrokes == 3);
    CHECK(AIStroke::plan(mannerOf(AIStyle::SafetyPlayer), 0.0, 0.5, 3.0).total() == Approx(3.0));
}

TEST_CASE("A match shows the computer's cue on the line it then plays", "[ai][turn][match]") {
    Watched w(AIStyle::Balanced);
    double t = 0.0, cueAt = -1.0, lastProgress = 0.0;
    bool wasOut = false, hitting = false;
    AITurn seen{};
    while (w.mc.phase() == TurnPhase::Aiming && t < 12.0) {
        const AITurn now = w.mc.aiTurn();
        if (now.cueOut && !wasOut) cueAt = t, lastProgress = 0.0;
        if (wasOut) CHECK(now.cueOut);
        if (now.cueOut) {
            if (wasOut) CHECK(now.shot.aimYaw == seen.shot.aimYaw); // It never changes its mind on the way
            seen = now;
            hitting = hitting || now.hitting;
            if (!now.hitting) CHECK(now.power == 0.0);
        } else {
            CHECK(now.power == 0.0);
        }
        CHECK(now.progress >= lastProgress - 1e-9);
        lastProgress = now.progress;
        wasOut = now.cueOut;
        w.mc.update(1.0 / 60.0);
        t += 1.0 / 60.0;
    }
    REQUIRE(w.mc.phase() == TurnPhase::Simulating);
    CHECK(cueAt >= AIStroke::kMinStudy - 0.02);
    CHECK(hitting);
    CHECK(t >= 2.4);
    CHECK(t <= 5.7);
    CHECK(w.mc.lastShot().aimYaw == seen.shot.aimYaw);
    CHECK(w.mc.lastShot().cueSpeed == seen.shot.cueSpeed);
    CHECK_FALSE(w.mc.aiTurn().cueOut);
}

TEST_CASE("Skipping the wait plays the same shot at once", "[ai][turn][match]") {
    const auto play = [](double skipAt) {
        Watched w(AIStyle::SafetyPlayer);
        double t = 0.0;
        bool skipped = false;
        while (w.mc.phase() == TurnPhase::Aiming && t < 12.0) {
            if (!skipped && t >= skipAt) {
                w.mc.skipAIWait();
                skipped = true;
            }
            w.mc.update(1.0 / 60.0);
            t += 1.0 / 60.0;
        }
        REQUIRE(w.mc.phase() == TurnPhase::Simulating);
        return std::pair{t, w.mc.lastShot()};
    };
    const auto [slow, a] = play(1e9);
    const auto [fast, b] = play(0.0);
    const auto [late, c] = play(1.5);
    CHECK(slow >= 3.9);
    CHECK(fast < 1.0);
    CHECK(late < 2.5);
    CHECK(a.aimYaw == b.aimYaw);
    CHECK(a.cueSpeed == b.cueSpeed);
    CHECK(a.aimYaw == c.aimYaw);
}

TEST_CASE("Skipping does nothing on the player's turn or during a shot", "[ai][turn][match]") {
    MatchConfig cfg{};
    cfg.playMode = PlayMode::VsAI;
    MatchController mc;
    mc.startMatch(cfg);
    mc.skipAIWait();
    CHECK_FALSE(mc.aiTurn().cueOut);
    Watched w(AIStyle::Balanced);
    while (w.mc.phase() == TurnPhase::Aiming) w.mc.update(1.0 / 60.0);
    w.mc.skipAIWait(); // Its own shot is running: the turn after it must not be hurried
    while (w.mc.phase() == TurnPhase::Simulating) w.mc.update(1.0 / 60.0);
    if (w.mc.isAITurn() && w.mc.phase() == TurnPhase::Aiming) {
        w.mc.update(1.0 / 60.0);
        CHECK_FALSE(w.mc.aiTurn().cueOut);
    }
}

TEST_CASE("The computer never lets a short shot clock run out", "[ai][turn][match]") {
    Watched w(AIStyle::SafetyPlayer, true, 5.0);
    while (w.mc.phase() == TurnPhase::Aiming) w.mc.update(1.0 / 60.0);
    CHECK(w.mc.phase() == TurnPhase::Simulating);
    CHECK(w.mc.shotClockRemaining() > 1.0);
}

TEST_CASE("Conceding while the computer lines up leaves nothing of its shot behind", "[ai][turn][match]") {
    Watched w(AIStyle::Balanced);
    for (int i = 0; i < 60 * 8 && !w.mc.aiTurn().cueOut; ++i) w.mc.update(1.0 / 60.0);
    REQUIRE(w.mc.aiTurn().cueOut);
    w.mc.concedeFrame();
    CHECK_FALSE(w.mc.aiTurn().cueOut);
    w.mc.startNextFrame();
    CHECK_FALSE(w.mc.aiTurn().cueOut);
}

TEST_CASE("The computer jumps over a ball in its way, from Medium up, and not in snooker", "[ai][jump]") {
    const TableSpec spec = TableSpec::joyQ8NineBall();
    const TableGeometry geom(spec);
    const NineBallRules rules(geom);
    Blocked b(spec, rules);
    b.put(1, {0.05, -0.55});
    for (int i = 0; i < 5; ++i) b.put(2 + i, {0.05 + (i - 2) * 2.02 * spec.ballRadius, 0.20});
    PhysicsSolver physics(geom);
    int jumps[3] = {}, hits = 0;
    for (int level = 0; level < 3; ++level) {
        for (uint64_t seed = 1; seed <= 6; ++seed) {
            AIPlayer ai;
            ai.configure(static_cast<AIDifficulty>(level), seed);
            const auto p = ai.plan(rules, physics, b.state, b.table);
            if (p.shot.elevationDeg < spec.minJumpElevationDeg) continue;
            ++jumps[level];
            CHECK(p.ease == 0.0); // It takes its time over one
            TableState t = b.table;
            hits += physics.simulateShotToRest(t, p.shot).firstHitBallId == 1;
        }
    }
    CHECK(jumps[0] == 0);
    CHECK(jumps[1] == 6);
    CHECK(jumps[2] == 6);
    CHECK(hits >= 9);
    const auto snookerRules = makeRuleset(GameRulesetType::Snooker, geom);
    CHECK_FALSE(snookerRules->allowsJumpShots());
    CHECK(rules.allowsJumpShots());
}

TEST_CASE("The computer calls a push-out in American 9-ball when it has nothing to play", "[ai][pushout]") {
    const TableSpec spec = TableSpec::joyQ8NineBall();
    const TableGeometry geom(spec);
    const NineBallRules rules(geom);
    Blocked b(spec, rules);
    const Vec2 cue{0.05, 0.55}, on{0.35, -0.90}, way = (on - cue) / (on - cue).length();
    b.put(1, on);
    for (int i = 0; i < 3; ++i) b.put(2 + i, cue + way * 0.3 + Vec2{-way.z, way.x} * ((i - 1) * 2.02 * spec.ballRadius));
    PhysicsSolver physics(geom);
    const auto plan = [&](AIDifficulty level) {
        AIPlayer ai;
        ai.configure(level, 3);
        return ai.plan(rules, physics, b.state, b.table);
    };
    CHECK_FALSE(plan(AIDifficulty::Pro).pushOut); // Only right after the break
    b.state.pushOutAvailable = true;
    CHECK_FALSE(plan(AIDifficulty::Easy).pushOut);
    CHECK(plan(AIDifficulty::Medium).pushOut);
    const auto pro = plan(AIDifficulty::Pro);
    REQUIRE(pro.pushOut);
    RulesState s = b.state;
    TableState t = b.table;
    s.pushOutDeclared = true;
    rules.prepareShot(s, t);
    rules.evaluateShot(s, t, physics.simulateShotToRest(t, pro.shot));
    CHECK_FALSE(s.lastFoul.occurred);
    CHECK(s.phase == TurnPhase::PushOutDecision);
    // With an easy ball there is nothing to push out for
    b.put(kCueBallId, {0.35, -0.75});
    b.put(1, {0.50, -1.05});
    CHECK_FALSE(plan(AIDifficulty::Pro).pushOut);
}

TEST_CASE("The better computer players use side spin, on pots they are likely to make", "[ai][side]") {
    const TableGeometry geom(tableSpecFor(GameRulesetType::NineBall, TableSizeOption::JoyQ8_9ft, PocketSize::Standard));
    const NineBallRules rules(geom);
    PhysicsSolver physics(geom);
    int side[3] = {}, made[3] = {};
    for (int level = 0; level < 3; ++level) {
        std::mt19937_64 rng(11);
        const auto spot = [&rng](double half) {
            return (static_cast<double>(rng() >> 11) * 0x1.0p-53 * 2.0 - 1.0) * (half - 0.08);
        };
        for (int i = 0; i < (level == 1 ? 600 : 120); ++i) {
            Blocked b(geom.spec(), rules);
            for (const int id : {0, 1, 2, 9}) {
                Vec2 p{};
                do p = {spot(geom.spec().halfWidth()), spot(geom.spec().halfLength())};
                while (!geom.isPositionFree(b.table, p, id));
                b.put(id, p);
            }
            AIPlayer ai;
            ai.configure(static_cast<AIDifficulty>(level), 5 + static_cast<uint64_t>(i));
            const ShotInput s = ai.plan(rules, physics, b.state, b.table).shot;
            if (s.tipOffsetX == 0.0) continue;
            ++side[level];
            CHECK_FALSE(isMiscue(s, geom.spec().maxCueSpeed));
            TableState t = b.table;
            physics.simulateShotToRest(t, s);
            made[level] += t.balls[1].pocketed;
        }
    }
    CAPTURE(side[1], made[1], side[2], made[2]);
    CHECK(side[0] == 0);
    CHECK(side[1] >= 5);
    CHECK(side[2] >= 5);
    CHECK(made[1] >= 0.6 * side[1]); // Medium misses more with side, and allows for it
    CHECK(made[2] >= 0.75 * side[2]);
}

TEST_CASE("Side spin, jumps and push-outs start with the rivals close to Medium", "[ai][career]") {
    const auto tricks = [](double skill, AIStyle style) {
        AIPlayer ai;
        ai.configure(skill, style, 1);
        return ai.profile().tricks;
    };
    CHECK_FALSE(tricks(0.0, AIStyle::Balanced));
    CHECK_FALSE(tricks(0.3, AIStyle::Balanced));
    CHECK(tricks(0.5, AIStyle::Balanced));
    CHECK(tricks(0.58, AIStyle::SafetyPlayer)); // Captain Sable
    CHECK(tricks(1.0, AIStyle::PositionPlayer));
}

TEST_CASE("The camera stands beside the computer's cue in the cue view only", "[ai][turn][camera]") {
    using namespace snooker::input;
    CameraContext c{};
    c.cueBall = {0.2, 0.028, 0.6};
    c.aimYaw = 0.4;
    const auto settle = [](CameraRig& rig, const CameraContext& ctx, double s) {
        for (double t = 0.0; t < s; t += 1.0 / 60.0) rig.update(ctx, {}, 1.0 / 60.0);
    };
    CameraRig rig;
    rig.snap(c);
    const Vec3 own = rig.pose().position;
    c.opponentTurn = c.opponentCue = true;
    c.aimYaw = 2.6;
    settle(rig, c, 0.85); // There before the quickest rival hits
    const double off = CameraRig::angleDelta(rig.yaw(), c.aimYaw);
    CHECK(off > 0.25); // On this side the cue comes in from the left: the dial is at the right
    CHECK(off < 0.8);
    const Vec3 beside = rig.pose().position;
    CHECK((beside - own).length() > 1.0);
    settle(rig, c, 1.0);
    CHECK((rig.pose().position - beside).length() < 0.02); // And still

    // After its shot it stays on the table until the next cue comes out
    c.simulating = true;
    c.opponentCue = false;
    settle(rig, c, 3.0);
    const Vec3 above = rig.pose().position;
    c.simulating = false;
    settle(rig, c, 2.0);
    CHECK((rig.pose().position - above).length() < 0.02);
    c.opponentTurn = false; // The player's turn
    c.aimYaw = 0.4;
    settle(rig, c, 2.5);
    CHECK((rig.pose().position - own).length() < 0.02);

    for (const CameraMode m : {CameraMode::FreeOrbit, CameraMode::TopDown}) {
        CameraRig other;
        other.setMode(m);
        CameraContext d{};
        d.cueBall = c.cueBall;
        other.snap(d);
        const Vec3 before = other.pose().position;
        d.opponentTurn = d.opponentCue = true;
        d.aimYaw = 2.6;
        settle(other, d, 1.5);
        CHECK((other.pose().position - before).length() < 1e-6);
    }
}

TEST_CASE("The words of the computer's turn", "[ai][turn][text]") {
    AITurn t{};
    CHECK(ui::opponentLine(t, "Mei Harrow") == "Mei Harrow is studying the table");
    t.cueOut = true;
    CHECK(ui::opponentLine(t, "Mei Harrow") == "Mei Harrow is lining up");
    t.hitting = true;
    CHECK(ui::opponentLine(t, "Mei Harrow").empty());
    t.pushOut = true;
    CHECK(ui::opponentLine(t, "Mei Harrow") == "Mei Harrow calls a push-out");
    CHECK(ui::skipHint() == "Space: skip the wait");
    CHECK(ui::skipHint(input::PadStyle::Xbox).ends_with(": skip the wait"));
}

TEST_CASE("Holding the key while the balls roll makes them faster", "[ai][turn][faster]") {
    using input::FastForward;
    FastForward f;
    // The press that played the shot is still down as the balls start
    CHECK(f.update(false, false, false) == 1.0);
    CHECK(f.update(true, true, false) == 1.0);
    CHECK(f.update(true, true, false) == 1.0);
    CHECK(f.update(true, false, false) == 1.0);
    CHECK(f.update(true, true, false) == FastForward::kRate); // Pressed anew
    CHECK(f.update(true, true, false) == FastForward::kRate);
    CHECK(f.update(true, false, false) == 1.0);
    CHECK(f.update(true, true, false) == FastForward::kRate);
    CHECK(f.update(false, true, false) == 1.0); // The balls have stopped
    CHECK(f.update(true, true, false) == 1.0);  // Held on into the player's next shot

    FastForward g; // Held since the computer was thinking
    g.update(false, true, true);
    CHECK(g.update(true, true, true) == FastForward::kRate);
    CHECK(ui::fasterHint(false) == "Hold Space: faster");
    CHECK(ui::fasterHint(true) == "3x speed");
}

TEST_CASE("A hurried shot ends exactly as it would have", "[ai][turn][faster]") {
    const auto play = [](double rate) {
        MatchController mc;
        MatchConfig cfg{};
        cfg.playMode = PlayMode::Local2Player;
        mc.startMatch(cfg);
        mc.placeCueBall(mc.geometry().findValidCueBallSpot(true, false, mc.table()));
        ShotInput s{};
        s.cueSpeed = 9.0;
        mc.executeShot(s);
        while (mc.phase() == TurnPhase::Simulating) mc.update(rate / 60.0);
        return mc.table();
    };
    const TableState a = play(1.0), b = play(input::FastForward::kRate);
    REQUIRE(a.balls.size() == b.balls.size());
    for (std::size_t i = 0; i < a.balls.size(); ++i) {
        CHECK(a.balls[i].pos.x == b.balls[i].pos.x);
        CHECK(a.balls[i].pos.z == b.balls[i].pos.z);
        CHECK(a.balls[i].pocketed == b.balls[i].pocketed);
    }
}

TEST_CASE("Live, no frame waits for the computer's plan, and it plays the same shot", "[ai][turn][match]") {
    Watched still(AIStyle::Balanced);
    while (still.mc.phase() == TurnPhase::Aiming) still.mc.update(1.0 / 60.0);

    int early = 0;
    for (int i = 0; i < 12; ++i) { // On a busy PC a plan may just be there in time
        Watched w(AIStyle::Balanced);
        w.mc.setLive(true);
        w.mc.skipAIWait();
        w.mc.update(1.0 / 60.0); // The plan has only just been asked for
        early += w.mc.phase() == TurnPhase::Aiming && !w.mc.aiTurn().cueOut;
        for (int k = 0; k < 60 * 60 && w.mc.phase() == TurnPhase::Aiming; ++k) {
            w.mc.update(1.0 / 60.0);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        REQUIRE(w.mc.phase() == TurnPhase::Simulating);
        CHECK(w.mc.lastShot().aimYaw == still.mc.lastShot().aimYaw);
        CHECK(w.mc.lastShot().cueSpeed == still.mc.lastShot().cueSpeed);
    }
    CHECK(early > 0);

    // However long the plan took, the cue still comes out from the start
    int late = 0;
    for (int i = 0; i < 12; ++i) {
        Watched w(AIStyle::Balanced);
        w.mc.setLive(true);
        for (int k = 0; k < 400; ++k) w.mc.update(0.1); // Far more time than any study, in no time at all
        if (w.mc.phase() != TurnPhase::Aiming || w.mc.aiTurn().cueOut || w.mc.aiTurn().progress < 1.0) continue; // The plan was there already
        ++late;
        for (int k = 0; k < 5000 && !w.mc.aiTurn().cueOut; ++k) {
            w.mc.update(1.0 / 240.0);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        REQUIRE(w.mc.aiTurn().cueOut);
        CHECK_FALSE(w.mc.aiTurn().hitting);
        CHECK(w.mc.aiTurn().progress < 0.05);
    }
    CHECK(late > 0);
}
