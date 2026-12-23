#include "core/lag_rules.hpp"

#include <algorithm>
#include <cmath>

namespace snooker {

namespace {
constexpr int kOtherBall = 1;
} // namespace

TableState lagTable(const TableGeometry& geometry) {
    const TableSpec& s = geometry.spec();
    TableState t{};
    for (std::size_t i = 0; i < t.balls.size(); ++i) {
        BallState& b = t.balls[i];
        b.id = static_cast<int>(i);
        b.number = 0;
        b.group = BallGroup::Cue; // Both look like the cue ball: they change places between the turns
        b.pocketed = true;
        b.inTable = false;
    }
    for (const int id : {kCueBallId, kOtherBall})
        pool::restoreToSlate(t.balls[static_cast<std::size_t>(id)], {(id == kCueBallId ? -0.25 : 0.25) * s.playWidth, s.headStringZ}, s.ballRadius);
    return t;
}

double lagGap(const TableGeometry& geometry, const BallState& ball, const ShotTelemetry& t, double startX) {
    const TableSpec& s = geometry.spec();
    if (!pool::isOnTable(ball) || t.cueBallPocketed || t.ballOffTable || t.timedOut) return LagRules::kNoGood;
    int foot = 0;
    double last = -1.0;
    for (const ImpactEvent& e : t.events) {
        if (e.type == ImpactType::CueStrike) continue;
        if (e.type != ImpactType::BallCushion || e.position.x * startX <= 0.0) return LagRules::kNoGood;
        if (std::abs(e.position.x) > s.halfWidth() - 2.0 * s.ballRadius) return LagRules::kNoGood; // A side cushion
        if (e.position.z < 0.0) {
            if (foot == 0 || e.time - last > 0.05) ++foot;
            last = e.time;
        } else if (foot == 0) {
            return LagRules::kNoGood; // Played backwards, off the near cushion
        }
    }
    if (foot != 1 || ball.pos.x * startX <= 0.0) return LagRules::kNoGood;
    // Beyond where the cushions let a ball rest: in the mouth of a pocket
    constexpr double kSlack = 0.001;
    if (ball.pos.z > s.halfLength() - s.ballRadius + kSlack || std::abs(ball.pos.x) > s.halfWidth() - s.ballRadius + kSlack) return LagRules::kNoGood;
    return std::max(0.0, s.halfLength() - s.ballRadius - ball.pos.z);
}

MatchConfig lagFor(const MatchConfig& match) {
    MatchConfig c = match;
    c.drill = lagTable(TableGeometry(tableSpecFor(match.ruleset, match.tableSize, match.pockets)));
    c.lag = true;
    c.bestOfFrames = 1;
    c.shotClockEnabled = false;
    c.firstBreaker = 0;
    return c;
}

bool computerBreaks(const MatchConfig& match) {
    const TableGeometry geometry(tableSpecFor(match.ruleset, match.tableSize, match.pockets));
    return makeRuleset(match.ruleset, geometry)->usesPowerBreak();
}

void LagRules::startFrame(RulesState& rules, TableState& table, int, uint64_t, bool) const {
    table = lagTable(geom_);
    startDrill(rules, table);
}

void LagRules::evaluateShot(RulesState& rules, TableState& table, const ShotTelemetry& t) const {
    const int player = rules.activePlayer;
    const TableState fresh = lagTable(geom_);
    const double startX = fresh.balls[static_cast<std::size_t>(player)].pos.x;
    rules.lagGap[static_cast<std::size_t>(player)] = lagGap(geom_, table.cueBall(), t, startX);
    rules.phase = TurnPhase::Aiming;
    if (player == 0) {
        // The next player strikes the cue ball too, so the two change places. One in the other's half is
        // no good and only in the way.
        BallState stays = table.cueBall();
        const bool away = !pool::isOnTable(stays) || stays.pos.x * startX <= 0.0;
        stays.id = kOtherBall;
        table.balls[kOtherBall] = stays;
        if (away) table.balls[kOtherBall].inTable = false;
        table.cueBall() = fresh.balls[kOtherBall];
        table.cueBall().id = kCueBallId;
        rules.activePlayer = 1;
        return;
    }
    const double a = rules.lagGap[0], b = rules.lagGap[1];
    const bool aGood = a >= 0.0, bGood = b >= 0.0;
    if (aGood == bGood && (!aGood || std::abs(a - b) < kEven)) { // Both no good, or level
        const double simTime = table.simTime;
        table = fresh;
        table.simTime = simTime;
        rules.lagGap = {kNotPlayed, kNotPlayed};
        ++rules.reracks;
        rules.activePlayer = 0;
        return;
    }
    rules.frameWinner = !bGood || (aGood && a < b) ? 0 : 1;
    rules.phase = TurnPhase::FrameOver;
}

std::optional<ShotInput> LagRules::onlyShot(const PhysicsSolver& physics, const TableState& table) const {
    // Straight up the table, at the least speed that brings it back to the head cushion
    const TableSpec& s = geom_.spec();
    ShotInput shot{};
    double lo = 0.3, hi = 0.5 * s.maxCueSpeed;
    for (int i = 0; i < 14; ++i) {
        shot.cueSpeed = 0.5 * (lo + hi);
        TableState run = table;
        const ShotTelemetry t = physics.simulateShotToRest(run, shot);
        const bool back = std::any_of(t.events.begin(), t.events.end(), [](const ImpactEvent& e) { return e.type == ImpactType::BallCushion && e.position.z > 0.0; });
        (back ? hi : lo) = shot.cueSpeed;
    }
    shot.cueSpeed = lo;
    return shot;
}

} // namespace snooker
