// Career rivals: the ladder gets harder, and the styles really play differently.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/career/rivals.hpp"
#include "core/ai_player.hpp"
#include "core/physics_solver.hpp"
#include "core/ruleset.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace snooker;

namespace {

struct Side {
    AIPersona who;
    int wins = 0, shots = 0, kept = 0;
    double pace = 0.0, breakPace = 0.0;
    int breaks = 0;
};

// Plays whole racks of AI against AI through the real physics and rules. False if one never ends.
bool playRacks(GameRulesetType mode, PocketSize pockets, int racks, uint64_t seed, Side (&side)[2]) {
    const TableGeometry geom(tableSpecFor(mode, tournamentSize(mode), pockets));
    const PhysicsSolver physics(geom);
    const auto rules = makeRuleset(mode, geom);
    AIPlayer ai[2];
    for (int i = 0; i < 2; ++i) ai[i].configure(side[i].who.skill, side[i].who.style, seed * 2 + static_cast<uint64_t>(i) + 1);
    for (int rack = 0; rack < racks; ++rack) {
        RulesState s{};
        TableState t{};
        rules->startFrame(s, t, rack % 2, seed * 1000 + static_cast<uint64_t>(rack), false);
        for (int turn = 0; turn < 500 && !isFrameEndPhase(s.phase); ++turn) {
            const int me = s.activePlayer;
            if (isPlacementPhase(s.phase)) {
                pool::restoreToSlate(t.cueBall(), ai[me].planCuePlacement(*rules, s, t), geom.spec().ballRadius);
                s.phase = TurnPhase::Aiming;
                rules->onControllerEdit(s, t);
                continue;
            }
            if (s.phase == TurnPhase::PushOutDecision) {
                rules->applyPushOutChoice(s, t, ai[me].choosePlayAfterPushOut(*rules, s, t));
                continue;
            }
            const bool isBreak = s.isBreakShot;
            const ShotInput shot = ai[me].planShot(*rules, physics, s, t, &s.calledPocket);
            rules->prepareShot(s, t);
            const ShotTelemetry tel = physics.simulateShotToRest(t, shot);
            rules->evaluateShot(s, t, tel);
            if (isBreak) {
                ++side[me].breaks;
                side[me].breakPace += shot.cueSpeed;
                continue;
            }
            ++side[me].shots;
            side[me].pace += shot.cueSpeed;
            if (s.frameWinner == me || (s.frameWinner < 0 && s.activePlayer == me)) ++side[me].kept;
        }
        if (s.frameWinner < 0) return false;
        ++side[s.frameWinner].wins;
    }
    return true;
}

} // namespace

TEST_CASE("AI skill 0, 0.5 and 1 are the Easy, Medium and Pro opponents", "[career][ai]") {
    const std::pair<double, AIDifficulty> levels[] = {
        {0.0, AIDifficulty::Easy}, {0.5, AIDifficulty::Medium}, {1.0, AIDifficulty::Pro}};
    for (const auto& [skill, level] : levels) {
        AIPlayer a, b;
        a.configure(skill, AIStyle::Balanced, 1);
        b.configure(level, 1);
        CHECK(a.profile().potCandidates == b.profile().potCandidates);
        CHECK(a.profile().potVariants == b.profile().potVariants);
        CHECK(a.profile().kickProbes == b.profile().kickProbes);
        CHECK(a.profile().aimSigmaRad == Catch::Approx(b.profile().aimSigmaRad));
        CHECK(a.profile().speedSigmaFrac == Catch::Approx(b.profile().speedSigmaFrac));
        CHECK(a.profile().positionWeight == Catch::Approx(b.profile().positionWeight));
        CHECK(a.profile().breakPace == Catch::Approx(b.profile().breakPace));
        CHECK(a.profile().tactics == b.profile().tactics);
    }
}

TEST_CASE("AI skill: each step up the ladder aims better", "[career][ai]") {
    double last = 1.0;
    for (int i = 0; i <= 20; ++i) {
        AIPlayer a;
        a.configure(i / 20.0, AIStyle::Balanced, 1);
        CHECK(a.profile().aimSigmaRad < last);
        last = a.profile().aimSigmaRad;
    }
}

// Over 300 racks Medium beats Easy in 80% and Pro beats Medium in 87%. Of 40 racks, 26 is well
// under both and well over an even match.
TEST_CASE("Career: a Medium-level rival wins clearly more racks than an Easy one", "[career][ai][duel]") {
    Side s[2] = {{{0.5, AIStyle::Balanced}}, {{0.0, AIStyle::Balanced}}};
    REQUIRE(playRacks(GameRulesetType::Heyball, PocketSize::Standard, 40, 7, s));
    CAPTURE(s[0].wins, s[1].wins);
    CHECK(s[0].wins >= 26);
}

TEST_CASE("Career: a Pro-level rival wins clearly more racks than a Medium one", "[career][ai][duel]") {
    Side s[2] = {{{1.0, AIStyle::Balanced}}, {{0.5, AIStyle::Balanced}}};
    REQUIRE(playRacks(GameRulesetType::Heyball, PocketSize::Standard, 40, 7, s));
    CAPTURE(s[0].wins, s[1].wins);
    CHECK(s[0].wins >= 26);
}

TEST_CASE("Career styles: the attacker hits harder and the big breaker breaks hardest", "[career][ai][duel]") {
    Side a[2] = {{{0.5, AIStyle::Attacker}}, {{0.5, AIStyle::SafetyPlayer}}};
    REQUIRE(playRacks(GameRulesetType::Heyball, PocketSize::Standard, 8, 11, a));
    CHECK(a[0].pace / a[0].shots > 1.2 * a[1].pace / a[1].shots);
    Side b[2] = {{{0.5, AIStyle::BigBreaker}}, {{0.5, AIStyle::Balanced}}};
    REQUIRE(playRacks(GameRulesetType::Heyball, PocketSize::Standard, 8, 11, b));
    CHECK(b[0].breakPace / b[0].breaks > 1.08 * b[1].breakPace / b[1].breaks);
}

TEST_CASE("Career styles: the safety player turns down risky pots", "[career][ai]") {
    // Long, thin pots with a second ball to hide behind; the balanced player takes them all on
    const TableGeometry geom(tableSpecFor(GameRulesetType::NineBall, TableSizeOption::JoyQ8_9ft, PocketSize::Club));
    const PhysicsSolver physics(geom);
    const auto rules = makeRuleset(GameRulesetType::NineBall, geom);
    const double R = geom.spec().ballRadius;
    const auto potsTried = [&](AIStyle style) {
        int pots = 0;
        for (int i = 0; i < 24; ++i) {
            RulesState s{};
            TableState t{};
            rules->startFrame(s, t, 0, 7, false);
            s.isBreakShot = false;
            s.phase = TurnPhase::Aiming;
            for (auto& b : t.balls) b.pocketed = b.id > 2;
            pool::restoreToSlate(t.cueBall(), {-0.35 + 0.1 * (i % 8), 1.0}, R);
            pool::restoreToSlate(t.balls[1], {0.30 - 0.12 * (i % 5), -0.45 - 0.08 * (i % 4)}, R);
            pool::restoreToSlate(t.balls[2], {0.05 * (i % 6), 0.1}, R);
            AIPlayer ai;
            ai.configure(0.4, style, 5 + static_cast<uint64_t>(i));
            // What it means to play, before its hand shakes
            const ShotInput shot = ai.planShot(*rules, physics, s, t);
            TableState after = t;
            // A pot attempt sends the 1 at a pocket: near enough that it drops or rattles
            physics.simulateShotToRest(after, shot);
            double nearest = 1e9;
            const Vec2 one{after.balls[1].pos.x, after.balls[1].pos.z};
            for (const auto& p : geom.pockets()) nearest = std::min(nearest, (one - p.mouthCenter).length());
            if (after.balls[1].pocketed || nearest < 0.25) ++pots;
        }
        return pots;
    };
    const int balanced = potsTried(AIStyle::Balanced), safety = potsTried(AIStyle::SafetyPlayer);
    CAPTURE(balanced, safety);
    CHECK(safety < balanced);
}

TEST_CASE("Career styles: the gambler is steadier than most, then suddenly wild", "[career][ai]") {
    const TableGeometry geom(tableSpecFor(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft, PocketSize::Standard));
    const PhysicsSolver physics(geom);
    const auto rules = makeRuleset(GameRulesetType::Heyball, geom);
    RulesState s{};
    TableState t{};
    rules->startFrame(s, t, 0, 7, false);
    s.phase = TurnPhase::Aiming; // The break: always the same target, so only the error differs
    const auto errors = [&](AIStyle style) {
        AIPlayer ai;
        ai.configure(0.5, style, 77);
        std::vector<double> e;
        for (int i = 0; i < 400; ++i) e.push_back(std::abs(ai.planShot(*rules, physics, s, t).aimYaw));
        std::sort(e.begin(), e.end());
        return e;
    };
    const auto steady = errors(AIStyle::Balanced), gambler = errors(AIStyle::Gambler);
    CHECK(gambler[200] < 0.95 * steady[200]); // Half of the shots
    CHECK(gambler[380] > 1.3 * steady[380]);  // The worst one in twenty
}

TEST_CASE("Career styles: the position player leaves a better next shot", "[career][ai]") {
    // 9-ball, where the next ball is a single one and has to be planned for. At a skill where both
    // styles strike the ball equally well (styleEdge() takes some of the position player's away).
    const TableGeometry geom(tableSpecFor(GameRulesetType::NineBall, TableSizeOption::JoyQ8_9ft, PocketSize::Standard));
    const PhysicsSolver physics(geom);
    const auto rules = makeRuleset(GameRulesetType::NineBall, geom);
    const auto leave = [&](AIStyle style) {
        double sum = 0.0;
        int pots = 0;
        for (int i = 0; i < 48; ++i) {
            RulesState s{};
            TableState t{};
            rules->startFrame(s, t, 0, 7, false);
            s.isBreakShot = false;
            s.phase = TurnPhase::Aiming;
            for (auto& b : t.balls) b.pocketed = b.id > 3;
            const double R = geom.spec().ballRadius;
            pool::restoreToSlate(t.cueBall(), {-0.3 + 0.1 * (i % 7), 0.3 + 0.1 * (i % 3)}, R);
            pool::restoreToSlate(t.balls[1], {0.42 - 0.14 * (i % 6), -0.75 + 0.09 * (i % 5)}, R);
            pool::restoreToSlate(t.balls[2], {-0.45 + 0.18 * (i % 6), 1.05 - 0.11 * (i % 11)}, R);
            pool::restoreToSlate(t.balls[3], {0.5, 0.0}, R);
            if (!geom.isPositionFree(t, {t.balls[2].pos.x, t.balls[2].pos.z}, 2)) continue;
            AIPlayer ai;
            ai.configure(1.2, style, 9 + static_cast<uint64_t>(i));
            const ShotInput shot = ai.planShot(*rules, physics, s, t);
            rules->prepareShot(s, t);
            const ShotTelemetry tel = physics.simulateShotToRest(t, shot);
            rules->evaluateShot(s, t, tel);
            if (s.activePlayer != 0 || s.phase != TurnPhase::Aiming) continue;
            sum += AIPlayer::bestPotOpportunity(*rules, s, t);
            ++pots;
        }
        REQUIRE(pots >= 20);
        return sum / pots;
    };
    CHECK(leave(AIStyle::PositionPlayer) > 1.1 * leave(AIStyle::Attacker));
}

namespace {

// A 9-ball position to shoot from: the 1 is on, the 9 decides nothing unless it drops.
struct Position {
    TableGeometry geom{tableSpecFor(GameRulesetType::NineBall, TableSizeOption::JoyQ8_9ft, PocketSize::Club)};
    PhysicsSolver physics{geom};
    std::unique_ptr<IRuleset> rules = makeRuleset(GameRulesetType::NineBall, geom);
    RulesState state{};
    TableState table{};

    explicit Position(TurnPhase phase) {
        rules->startFrame(state, table, 0, 7, false);
        state.isBreakShot = false;
        state.phase = phase;
        for (auto& b : table.balls) b.pocketed = b.id != kCueBallId;
    }
    void put(int id, Vec2 at) { pool::restoreToSlate(table.balls[static_cast<std::size_t>(id)], at, geom.spec().ballRadius); }
};

} // namespace

TEST_CASE("Career styles: the safety player still takes an easy pot", "[career][ai]") {
    // The 1 sits in front of a corner. Other pockets are on too, long and thin, and some of those
    // promise a better next shot: they must not talk the player out of the tap-in.
    int potted = 0, played = 0;
    for (int i = 0; i < 20; ++i) {
        Position p(TurnPhase::Aiming);
        p.put(kCueBallId, {-0.25 + 0.05 * (i % 5), -0.55 - 0.06 * (i % 4)});
        p.put(1, {-0.50, -1.12});
        p.put(2, {0.45 - 0.09 * (i % 7), 0.90 - 0.15 * (i % 3)});
        p.put(9, {0.10, 0.40});
        AIPlayer ai;
        ai.configure(0.8, AIStyle::SafetyPlayer, 5 + static_cast<uint64_t>(i));
        const ShotInput shot = ai.planShot(*p.rules, p.physics, p.state, p.table);
        TableState after = p.table;
        p.physics.simulateShotToRest(after, shot);
        ++played;
        if (after.balls[1].pocketed) ++potted;
    }
    CAPTURE(potted, played);
    CHECK(potted >= 17);
}

TEST_CASE("AI weighs a risky pot against a surer one and a safety", "[career][ai]") {
    using Plan = AIPlayer::PotPlan;
    constexpr double kNone = -1e18, kWin = 1e5;
    // Everyone but the safety player asks for no minimum chance: the best pot is played
    CHECK(AIPlayer::weighPots(1200, 0.1, 1200, 0.0) == Plan::PlayBest);
    // The safety player (0.7)
    CHECK(AIPlayer::weighPots(1200, 0.9, 1200, 0.7) == Plan::PlayBest);
    CHECK(AIPlayer::weighPots(1200, 0.1, 1050, 0.7) == Plan::PlaySure); // A tap-in with a worse leave
    CHECK(AIPlayer::weighPots(1200, 0.1, kNone, 0.7) == Plan::TrySafety);
    CHECK(AIPlayer::weighPots(1200, 0.1, -2000, 0.7) == Plan::TrySafety); // The sure pot would foul
    CHECK(AIPlayer::weighPots(kWin, 0.1, 1050, 0.7) == Plan::PlayBest);   // Never turn down the frame
    CHECK(AIPlayer::weighPots(100, 1.0, kNone, 0.0) == Plan::TrySafety);  // No pot keeps the turn
    CHECK(AIPlayer::potBeatsSafety(-2000));
    CHECK(AIPlayer::potBeatsSafety(-150));
    CHECK_FALSE(AIPlayer::potBeatsSafety(120));
}

TEST_CASE("AI with ball in hand and no pot on stands where it can hit a ball", "[ai][placement]") {
    // The 1 is walled in on all sides but one: no pocket is open, yet it can be hit through the gap
    constexpr double kPi = 3.14159265358979323846;
    for (int i = 0; i < 8; ++i) {
        CAPTURE(i);
        Position p(TurnPhase::BallInHandAnywhere);
        const double R = p.geom.spec().ballRadius;
        const Vec2 one{0.0, 0.10};
        p.put(1, one);
        for (int k = 0; k < 7; ++k) {
            const double a = i * kPi / 4.0 + (60.0 + 40.0 * k) * kPi / 180.0;
            p.put(2 + k, {one.x + 4.2 * R * std::cos(a), one.z + 4.2 * R * std::sin(a)});
        }
        AIPlayer ai;
        ai.configure(AIDifficulty::Medium, 3);
        p.put(kCueBallId, ai.planCuePlacement(*p.rules, p.state, p.table));
        REQUIRE(AIPlayer::bestPotOpportunity(*p.rules, p.state, p.table) == 0.0);
        p.state.phase = TurnPhase::Aiming;
        p.rules->onControllerEdit(p.state, p.table);
        const Vec2 cue{p.table.cueBall().pos.x, p.table.cueBall().pos.z};
        ShotInput direct{};
        direct.aimYaw = std::atan2(one.x - cue.x, -(one.z - cue.z));
        direct.cueSpeed = 2.0;
        TableState t = p.table;
        CHECK(p.physics.simulateShotToRest(t, direct).firstHitBallId == 1);
    }
}

TEST_CASE("Career ladder: twenty rivals, each stronger than the last", "[career]") {
    const auto& list = career::rivals();
    std::set<std::string> names;
    std::set<GameRulesetType> gamesByStage[career::kStages];
    std::set<AIStyle> stylesByStage[career::kStages];
    for (int i = 0; i < career::kRivals; ++i) {
        const auto& r = list[static_cast<std::size_t>(i)];
        CAPTURE(i, text::tr(r.name));
        CHECK(names.insert(text::tr(r.name)).second);
        CHECK(std::string(text::tr(r.intro)).size() <= 60);
        CHECK(r.bestOf % 2 == 1);
        if (i > 0) {
            CHECK(r.skill > list[static_cast<std::size_t>(i - 1)].skill);
            // Pockets only ever get tighter
            CHECK(static_cast<int>(r.pockets) <= static_cast<int>(list[static_cast<std::size_t>(i - 1)].pockets));
        }
        if (career::isBoss(i)) CHECK(r.bestOf > list[static_cast<std::size_t>(i - 1)].bestOf);
        gamesByStage[career::stageOf(i)].insert(r.game);
        stylesByStage[career::stageOf(i)].insert(r.style);
    }
    CHECK(list.front().skill == 0.0);
    CHECK(list.back().skill > 1.0); // Stronger than the plain Pro opponent
    CHECK(gamesByStage[0].size() == 1); // Learn one game first
    CHECK(gamesByStage[1].size() == 2);
    CHECK(gamesByStage[2].size() == 3);
    CHECK(gamesByStage[3].size() == 3);
    for (const auto& styles : stylesByStage) CHECK(styles.size() >= 4);
}

TEST_CASE("Career match: the rival plays with their own skill and style", "[career]") {
    MatchController mc;
    mc.startMatch(career::matchFor(17, 5)); // The Locksmith
    CHECK(mc.config().playMode == PlayMode::VsAI);
    CHECK(mc.config().ruleset == GameRulesetType::NineBall);
    CHECK(std::string(text::tr(career::rivals()[17].name)) == "The Locksmith");
    CHECK(mc.framesToWin() == 3);
    CHECK(mc.ai().profile().minPotChance > 0.0);
    mc.startMatch(MatchConfig{}); // An ordinary match is not affected afterwards
    CHECK(mc.ai().profile().minPotChance == 0.0);
}

TEST_CASE("Career matches play snooker on the full-size table", "[career]") {
    for (int i = 0; i < career::kRivals; ++i) {
        const MatchConfig c = career::matchFor(i, 1);
        CHECK((c.tableSize == TableSizeOption::WPBSA_12ft) == (c.ruleset == GameRulesetType::Snooker));
    }
}
