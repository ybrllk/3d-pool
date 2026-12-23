#include "core/jump_watch.hpp"

#include <algorithm>
#include <cmath>

namespace snooker {

namespace {

constexpr double kOver = 0.0005;  // How far in plan the balls must overlap to count, m
constexpr double kAir = 1e-7;     // Height above resting that counts as in the air, m

// Has the cue ball met a cushion, a pocket or a ball other than `first` since the last look?
bool metSomethingElse(const ShotTelemetry& t, std::size_t from, int first) {
    for (std::size_t i = from; i < t.events.size(); ++i) {
        const ImpactEvent& e = t.events[i];
        if (e.type == ImpactType::CueStrike) continue;
        if (e.type == ImpactType::BallBall) {
            if (e.ballA == kCueBallId && e.ballB != first) return true;
            if (e.ballB == kCueBallId && e.ballA != first) return true;
        } else if (e.ballA == kCueBallId) {
            return true;
        }
    }
    return false;
}

} // namespace

void watchJump(const TableState& table, ShotTelemetry& telemetry, double ballRadius) {
    JumpWatch& w = telemetry.jump;
    if (w.done) return;
    const BallState& cue = table.cueBall();
    const double twoR = 2.0 * ballRadius;
    const bool gone = !cue.inTable || cue.pocketed;
    const bool inAir = !gone && (cue.pos.y > ballRadius + kAir || cue.vel.y > 0.0);
    const bool landed = !inAir || (w.vel.y < 0.0 && cue.vel.y > 0.0); // A bounce is a landing too
    const std::size_t seen = w.seenEvents;
    w.seenEvents = telemetry.events.size();
    const Vec3 before = w.vel; // Its flight up to this slice
    w.vel = cue.vel;

    const int first = telemetry.firstHitBallId;
    if (first < 0) {
        if (!inAir && w.over == 0) return; // Nothing to follow: nearly every slice of every shot
        for (const BallState& b : table.balls) {
            if (b.id == kCueBallId) continue;
            const uint32_t bit = uint32_t{1} << b.id;
            const double dx = cue.pos.x - b.pos.x, dz = cue.pos.z - b.pos.z;
            const double reach = twoR - kOver;
            if (inAir && b.inTable && !b.pocketed && dx * dx + dz * dz < reach * reach) {
                w.over |= bit;
            } else if (w.over & bit) { // Clear of it again, and never touched it
                w.over &= ~bit;
                w.ballId = std::max(w.ballId, b.id);
            }
        }
        return;
    }

    const BallState& hit = table.balls[static_cast<std::size_t>(first)];
    if (!w.contact) {
        w.contact = true;
        for (const BallState& b : table.balls) {
            // Still over another when it hit this one: jumped if more than halfway across, or else met together
            const double across = (cue.pos.x - b.pos.x) * before.x + (cue.pos.z - b.pos.z) * before.z;
            if (b.id != first && (w.over & (uint32_t{1} << b.id)) && across > 0.0) w.ballId = std::max(w.ballId, b.id);
        }
        const double up = cue.pos.y - hit.pos.y;
        const double plan = std::sqrt(std::max(0.0, twoR * twoR - up * up)); // Centre distance at this height
        w.above = up > 0.0 && plan < twoR - kOver;
        w.travel = {before.x, before.z};
        if (!w.above) { // Met it level, or as good as
            w.done = true;
            return;
        }
    }
    if (landed || metSomethingElse(telemetry, seen, first)) {
        const double past = (cue.pos.x - hit.pos.x) * w.travel.x + (cue.pos.z - hit.pos.z) * w.travel.z;
        if (past > 0.0) w.ballId = std::max(w.ballId, first);
        w.done = true;
    }
}

} // namespace snooker
