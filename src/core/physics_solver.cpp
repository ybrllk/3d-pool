#include "core/physics_solver.hpp"

#include "core/jump_watch.hpp"
#include "core/miscue.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace snooker {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kTipRestitution = 0.72; // Layered leather billiard/snooker tip
constexpr double kApproachEps = 1e-9;
constexpr int kMaxToiIterations = 64;
constexpr int kMaxProjectionPasses = 6;
constexpr double kDropDepth = 0.14;
constexpr double kAirEps = 1e-7; // Height above resting (m) that counts as airborne

// Squared horizontal centre distance at which two balls touch, given their height difference
// (a jumping ball meets a lower one higher up its side). Negative: one passes clean over the other.
inline double contactDistSq(const BallState& a, const BallState& b, double twoR) {
    const double dy = b.pos.y - a.pos.y;
    return twoR * twoR - dy * dy - (std::abs(dy) >= twoR ? 1.0 : 0.0);
}
inline bool isAirborne(const BallState& b, double R) { return b.pos.y > R + kAirEps || b.vel.y > 0.0; }
// Centre height after t seconds of flight (never below the slate).
inline double heightAfter(const BallState& b, double R, double g, double t) {
    if (!isAirborne(b, R)) return b.pos.y;
    return std::max(R, b.pos.y + b.vel.y * t - 0.5 * g * t * t);
}
// Ball-ball contact distance from the heights halfway through a slice.
inline double contactDistSqMid(const BallState& a, const BallState& b, double twoR, double R, double g, double t) {
    const double dy = heightAfter(b, R, g, 0.5 * t) - heightAfter(a, R, g, 0.5 * t);
    return twoR * twoR - dy * dy - (std::abs(dy) >= twoR ? 1.0 : 0.0);
}

enum class ToiKind : uint8_t {
    None = 0,
    BallBall,
    Rail,
    Knuckle,
    Throat,
    BackArc,
    PocketDrop
};

struct ToiEvent {
    ToiKind kind = ToiKind::None;
    double t = 0.0;
    int idxA = -1;
    int idxB = -1;
    Vec2 normal{};
};

bool isFiniteVec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool isFiniteQuat(const Quat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
}
} // namespace

PhysicsSolver::PhysicsSolver(const TableGeometry& geometry) : geom_(geometry) {}

CueRoom::Held PhysicsSolver::held(const TableState& state, const ShotInput& shot) const {
    return CueRoom(geom_.spec(), state, shot.aimYaw).hold(shot);
}

bool PhysicsSolver::slips(const TableState& state, const ShotInput& shot) const {
    const CueRoom::Held h = held(state, shot);
    return isMiscue(h.shot, geom_.spec().maxCueSpeed, h.steepDeg);
}

void PhysicsSolver::applyCueStrike(TableState& state, const ShotInput& asked,
                                   std::vector<ImpactEvent>* eventsOut) const {
    BallState& cue = state.cueBall();
    if (!cue.inTable || cue.pocketed) return;

    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double m = s.ballMass;
    const double M = s.cueMass;
    const double I = s.ballInertia();

    // What stands behind the cue ball raises the cue and closes the lower part of the ball
    const CueRoom::Held cueHeld = held(state, asked);
    const ShotInput& shot = cueHeld.shot;

    // Past the edge of what the chalk holds, the tip slips
    const TipSlip slip = slipOf(shot, s.maxCueSpeed, cueHeld.steepDeg);
    const double ox = slip.offsetX;
    const double oy = slip.offsetY;

    const double a = ox * R; // + = right side
    const double b = oy * R; // + = topspin, - = screw/backspin

    const double theta = cueHeld.elevationDeg * (kPi / 180.0);

    // Cue squirt (deflection opposite to horizontal tip offset)
    const double squirtYaw = -s.squirtFactor * ox;
    const double launchYaw = shot.aimYaw + squirtYaw + slip.yaw;

    const Vec3 aimDir{dm::sin(launchYaw), 0.0, -dm::cos(launchYaw)};
    const Vec3 right{dm::cos(launchYaw), 0.0, dm::sin(launchYaw)};
    const Vec3 up{0.0, 1.0, 0.0};

    const double vCue = std::clamp(shot.cueSpeed, 0.05, s.maxCueSpeed);

    // Rigid-body cue-tip impulse (Alciatore / Marlow formulation)
    const double denom = 1.0 + (m / M) + (2.5 / (R * R)) * (a * a + b * b);
    const double impulse = slip.push * ((1.0 + kTipRestitution) * m * vCue) / denom;

    // Linear launch velocity on the horizontal slate
    const double vHoriz = (impulse * dm::cos(theta)) / m;
    cue.vel = aimDir * vHoriz;
    // The downward part of the stroke goes into the slate, which throws the ball back up.
    // Only a deliberate jump stroke (the player's own elevation, not the automatic lift over a
    // rail) leaves the slate; ordinary elevated shots are unchanged.
    const double vUp = s.eSlateStrike * impulse * dm::sin(theta) / m;
    const bool jumps = shot.elevationDeg >= s.minJumpElevationDeg && vUp >= s.minHopSpeed && !isMiscue(shot, s.maxCueSpeed, cueHeld.steepDeg);
    cue.vel.y = jumps ? vUp : 0.0;

    // Spin from the impulse's lever arm about the ball's centre. The tip offset lies in the plane
    // square to the cue, so it tilts with the cue: a centre hit passes through the centre at any
    // elevation and spins nothing, and the height offset b gives the same follow or draw.
    // The side offset a keeps a spin axis square to the cue; elevated, that axis leans along the
    // shot line, which is swerve (scaled by swerveFactor for a controllable masse).
    const double effSinTheta = dm::sin(theta) * (1.0 + s.swerveFactor);
    const Vec3 strikeDir = aimDir * dm::cos(theta) - up * effSinTheta;

    cue.angVel = (right.cross(strikeDir) * a + up.cross(aimDir) * b) * (impulse / I);

    // Jump: the slate's push-back during the strike, with Coulomb friction on the contact slip
    // (the same impulse the slate gives a landing ball), so the ball leaves steeper and slower.
    if (cue.vel.y > 0.0) {
        const double pn = impulse * dm::sin(theta) / m + cue.vel.y;
        const double ux = cue.vel.x + cue.angVel.z * R;
        const double uz = cue.vel.z - cue.angVel.x * R;
        const double uMag = std::sqrt(ux * ux + uz * uz);
        if (uMag > 1e-9) {
            const double dv = std::min(s.muSlide * pn, uMag / 3.5);
            const double dvx = -dv * ux / uMag, dvz = -dv * uz / uMag;
            cue.vel.x += dvx;
            cue.vel.z += dvz;
            cue.angVel.x += -(2.5 / R) * dvz;
            cue.angVel.z += (2.5 / R) * dvx;
        }
    }

    if (eventsOut) {
        eventsOut->push_back(ImpactEvent{
            ImpactType::CueStrike, state.simTime, kCueBallId, -1, impulse, cue.pos
        });
    }
}

bool PhysicsSolver::isAtRest(const TableState& state) const {
    for (const auto& b : state.balls) {
        if (!b.inTable) continue;
        if (b.pocketed) {
            if (b.dropAnim < 1.0) return false;
            continue;
        }
        if (b.vel.lengthSq() > kRestLinearSpeed * kRestLinearSpeed) return false;
        if (b.angVel.lengthSq() > kRestAngularSpeed * kRestAngularSpeed) return false;
        if (isAirborne(b, geom_.spec().ballRadius)) return false;
        if (slidesOffPocketEdge(b)) return false; // Still rolling over the pocket edge
    }
    return true;
}

void PhysicsSolver::stepFixed(TableState& state, ShotTelemetry& telemetry,
                              int touchingBallId, Vec2 touchingInitPos) const {
    stepInterval(state, kFixedDt, &telemetry, touchingBallId, touchingInitPos);
}

bool PhysicsSolver::stepFixed(TableState& state, ShotTelemetry* telemetry,
                              int touchingBallId, Vec2 touchingInitPos) const {
    stepInterval(state, kFixedDt, telemetry, touchingBallId, touchingInitPos);
    return !isAtRest(state);
}

bool PhysicsSolver::step(TableState& state, double dt, ShotTelemetry* telemetry,
                         int touchingBallId) const {
    if (dt <= 0.0) return !isAtRest(state);

    Vec2 touchingInitPos{};
    if (touchingBallId >= 0 && touchingBallId < kMaxBalls) {
        touchingInitPos = {state.balls[touchingBallId].pos.x, state.balls[touchingBallId].pos.z};
    }

    // Clamp max frame dt to avoid spiral of death on frame hiccups
    const double clampedDt = std::min(dt, 0.05);
    const int fullSteps = static_cast<int>(std::floor((clampedDt + 1e-9) / kFixedDt));
    for (int i = 0; i < fullSteps; ++i) {
        stepInterval(state, kFixedDt, telemetry, touchingBallId, touchingInitPos);
    }

    const double rem = clampedDt - static_cast<double>(fullSteps) * kFixedDt;
    if (rem > 1e-9) {
        stepInterval(state, rem, telemetry, touchingBallId, touchingInitPos);
    }
    return !isAtRest(state);
}

bool PhysicsSolver::step(TableState& state, double dt, ShotTelemetry& telemetry,
                         int touchingBallId) const {
    return step(state, dt, &telemetry, touchingBallId);
}

ShotTelemetry PhysicsSolver::simulateShotToRest(TableState& state, const ShotInput& shot,
                                                int touchingBallId, double maxSimSeconds) const {
    ShotTelemetry telemetry{};
    telemetry.events.reserve(128);
    telemetry.pocketedBallIds.reserve(16);

    Vec2 touchingInitPos{};
    if (touchingBallId >= 0 && touchingBallId < kMaxBalls) {
        touchingInitPos = {state.balls[touchingBallId].pos.x, state.balls[touchingBallId].pos.z};
    }

    applyCueStrike(state, shot, &telemetry.events);

    const int maxSteps = std::max(1, static_cast<int>(std::ceil(maxSimSeconds / kFixedDt)));
    for (int i = 0; i < maxSteps; ++i) {
        stepFixed(state, telemetry, touchingBallId, touchingInitPos);
        if (i >= 4 && isAtRest(state)) {
            break;
        }
    }

    if (!isAtRest(state)) {
        telemetry.timedOut = true;
        const double R = geom_.spec().ballRadius;
        for (auto& b : state.balls) {
            if (!b.inTable) continue;
            b.vel = {0.0, 0.0, 0.0};
            b.angVel = {0.0, 0.0, 0.0};
            if (b.pocketed && b.dropAnim < 1.0) {
                b.dropAnim = 1.0;
                b.pos.y = R - kDropDepth;
            }
        }
    }

    telemetry.duration = telemetry.simulatedSeconds;
    return telemetry;
}

void PhysicsSolver::stepInterval(TableState& state, double dt, ShotTelemetry* telemetry,
                                 int touchingBallId, Vec2 touchingInitPos) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double twoR = 2.0 * R;

    // While a ball is in the air its height changes by up to ~1 cm a step, so contacts that
    // depend on it (ball over ball, ball over a cushion) are swept in 8 shorter slices.
    constexpr int kAirSubsteps = 8;
    if (dt > kFixedDt / kAirSubsteps + 1e-12) {
        bool anyAir = false;
        for (const auto& b : state.balls)
            if (b.inTable && !b.pocketed && isAirborne(b, R)) anyAir = true;
        if (anyAir) {
            for (int k = 0; k < kAirSubsteps; ++k)
                stepInterval(state, dt / kAirSubsteps, telemetry, touchingBallId, touchingInitPos);
            return;
        }
    }

    const double startSimTime = state.simTime;
    double remaining = dt;

    const auto& rails = geom_.rails();
    const auto& knuckles = geom_.knuckles();
    const auto& throats = geom_.throatWalls();
    const auto& backArcs = geom_.pocketBackArcs();
    const auto& pockets = geom_.pockets();

    std::array<int, kMaxBalls> active{};

    for (int iter = 0; iter < kMaxToiIterations && remaining > 1e-12; ++iter) {
        int activeCount = 0;
        for (int i = 0; i < kMaxBalls; ++i) {
            const auto& b = state.balls[i];
            if (b.inTable && !b.pocketed) {
                active[activeCount++] = i;
            }
        }

        ToiEvent best{};
        best.t = remaining;

        // 1. Swept Sphere-Sphere TOI
        for (int ai = 0; ai < activeCount; ++ai) {
            const int i = active[ai];
            const BallState& ba = state.balls[i];
            const double vASq = ba.vel.x * ba.vel.x + ba.vel.z * ba.vel.z;

            for (int aj = ai + 1; aj < activeCount; ++aj) {
                const int j = active[aj];
                const BallState& bb = state.balls[j];
                const double vBSq = bb.vel.x * bb.vel.x + bb.vel.z * bb.vel.z;
                if (vASq <= 1e-18 && vBSq <= 1e-18) continue;

                const double dpx = bb.pos.x - ba.pos.x;
                const double dpz = bb.pos.z - ba.pos.z;
                const double dvx = bb.vel.x - ba.vel.x;
                const double dvz = bb.vel.z - ba.vel.z;

                const double bTerm = dpx * dvx + dpz * dvz;
                if (bTerm >= -kApproachEps * twoR) continue; // Separating or parallel

                const double contactSq = contactDistSqMid(ba, bb, twoR, R, s.gravity, remaining);
                if (contactSq <= 0.0) continue; // One ball flies clean over the other
                const double cTerm = dpx * dpx + dpz * dpz - contactSq;
                double tHit = -1.0;
                if (cTerm <= 1e-12) {
                    tHit = 0.0;
                } else {
                    const double aTerm = dvx * dvx + dvz * dvz;
                    if (aTerm > 1e-14) {
                        const double disc = bTerm * bTerm - aTerm * cTerm;
                        if (disc >= 0.0) {
                            tHit = cTerm / (-bTerm + std::sqrt(disc));
                        }
                    }
                }

                if (tHit >= 0.0 && tHit <= best.t) {
                    if (best.kind == ToiKind::None || tHit < best.t) {
                        best.kind = ToiKind::BallBall;
                        best.t = tHit;
                        best.idxA = i;
                        best.idxB = j;
                    }
                }
            }
        }

        // Single-ball static geometry & pocket TOI queries
        for (int ai = 0; ai < activeCount; ++ai) {
            const int i = active[ai];
            const BallState& ball = state.balls[i];
            const double vx = ball.vel.x;
            const double vz = ball.vel.z;
            const double vSq = vx * vx + vz * vz;
            // A jumping ball whose underside is above the rail top clears every cushion and jaw;
            // one still in the air cannot drop into a pocket until it lands.
            const bool inAir = isAirborne(ball, R);
            if (inAir && std::min(ball.pos.y, heightAfter(ball, R, s.gravity, remaining)) - R > s.railTopY) continue;

            // 6. Swept Sphere-Pocket Drop Shelf (also checks already-inside at v = 0)
            for (const auto& pk : pockets) {
                if (inAir) break;
                const double dpx = ball.pos.x - pk.dropCenter.x;
                const double dpz = ball.pos.z - pk.dropCenter.z;
                const double cTerm = dpx * dpx + dpz * dpz - pk.dropRadius * pk.dropRadius;

                double tHit = -1.0;
                if (cTerm <= 0.0) {
                    tHit = 0.0;
                } else if (vSq > 1e-14) {
                    const double bTerm = dpx * vx + dpz * vz;
                    if (bTerm < -kApproachEps * pk.dropRadius) {
                        const double disc = bTerm * bTerm - vSq * cTerm;
                        if (disc >= 0.0) {
                            tHit = cTerm / (-bTerm + std::sqrt(disc));
                        }
                    }
                }

                if (tHit >= 0.0 && tHit <= best.t) {
                    if (best.kind == ToiKind::None || tHit < best.t) {
                        best.kind = ToiKind::PocketDrop;
                        best.t = tHit;
                        best.idxA = i;
                        best.idxB = pk.index;
                    }
                }
            }

            if (vSq <= 1e-18) continue;

            // 2. Swept Sphere-Rail Segment (no lower -R cutoff on straight rails)
            for (int rIdx = 0; rIdx < static_cast<int>(rails.size()); ++rIdx) {
                const auto& rail = rails[rIdx];
                const double vn = -(vx * rail.normal.x + vz * rail.normal.z);
                if (vn <= kApproachEps) continue;

                const double abx = rail.b.x - rail.a.x;
                const double abz = rail.b.z - rail.a.z;
                const double lenSq = abx * abx + abz * abz;
                if (lenSq < 1e-12) continue;

                const double apx = ball.pos.x - rail.a.x;
                const double apz = ball.pos.z - rail.a.z;
                const double d0 = apx * rail.normal.x + apz * rail.normal.z;

                double tHit = -1.0;
                if (d0 <= R + 1e-9) {
                    const double proj0 = (apx * abx + apz * abz) / lenSq;
                    if (proj0 >= -1e-6 && proj0 <= 1.0 + 1e-6) {
                        tHit = 0.0;
                    }
                } else {
                    const double t = (d0 - R) / vn;
                    if (t >= 0.0 && t <= best.t) {
                        const double hx = apx + vx * t;
                        const double hz = apz + vz * t;
                        const double proj = (hx * abx + hz * abz) / lenSq;
                        if (proj >= -1e-6 && proj <= 1.0 + 1e-6) {
                            tHit = t;
                        }
                    }
                }

                if (tHit >= 0.0 && tHit <= best.t) {
                    if (best.kind == ToiKind::None || tHit < best.t) {
                        best.kind = ToiKind::Rail;
                        best.t = tHit;
                        best.idxA = i;
                        best.idxB = rIdx;
                        best.normal = rail.normal;
                    }
                }
            }

            // 3. Swept Sphere-Knuckle (convex circle)
            for (int kIdx = 0; kIdx < static_cast<int>(knuckles.size()); ++kIdx) {
                const auto& k = knuckles[kIdx];
                const double rad = k.radius + R;
                const double dpx = ball.pos.x - k.center.x;
                const double dpz = ball.pos.z - k.center.z;
                const double bTerm = dpx * vx + dpz * vz;
                if (bTerm >= -kApproachEps * rad) continue;

                const double cTerm = dpx * dpx + dpz * dpz - rad * rad;
                double tHit = -1.0;
                if (cTerm <= 1e-12) {
                    tHit = 0.0;
                } else if (vSq > 1e-14) {
                    const double disc = bTerm * bTerm - vSq * cTerm;
                    if (disc >= 0.0) {
                        tHit = cTerm / (-bTerm + std::sqrt(disc));
                    }
                }

                if (tHit >= 0.0 && tHit <= best.t) {
                    if (best.kind == ToiKind::None || tHit < best.t) {
                        best.kind = ToiKind::Knuckle;
                        best.t = tHit;
                        best.idxA = i;
                        best.idxB = kIdx;
                        best.normal = Vec2{dpx + vx * tHit, dpz + vz * tHit}.normalized();
                    }
                }
            }

            // 4. Swept Sphere-Throat Wall Segment
            for (int wIdx = 0; wIdx < static_cast<int>(throats.size()); ++wIdx) {
                const auto& wall = throats[wIdx];
                const double vn = -(vx * wall.normal.x + vz * wall.normal.z);
                if (vn <= kApproachEps) continue;

                const double abx = wall.b.x - wall.a.x;
                const double abz = wall.b.z - wall.a.z;
                const double lenSq = abx * abx + abz * abz;
                if (lenSq < 1e-12) continue;

                const double apx = ball.pos.x - wall.a.x;
                const double apz = ball.pos.z - wall.a.z;
                const double d0 = apx * wall.normal.x + apz * wall.normal.z;

                double tHit = -1.0;
                if (d0 <= R + 1e-9 && d0 > -R) {
                    const double proj0 = (apx * abx + apz * abz) / lenSq;
                    if (proj0 >= -1e-6 && proj0 <= 1.0 + 1e-6) {
                        tHit = 0.0;
                    }
                } else if (d0 > R) {
                    const double t = (d0 - R) / vn;
                    if (t >= 0.0 && t <= best.t) {
                        const double hx = apx + vx * t;
                        const double hz = apz + vz * t;
                        const double proj = (hx * abx + hz * abz) / lenSq;
                        if (proj >= -1e-6 && proj <= 1.0 + 1e-6) {
                            tHit = t;
                        }
                    }
                }

                if (tHit >= 0.0 && tHit <= best.t) {
                    if (best.kind == ToiKind::None || tHit < best.t) {
                        best.kind = ToiKind::Throat;
                        best.t = tHit;
                        best.idxA = i;
                        best.idxB = wIdx;
                        best.normal = wall.normal;
                    }
                }
            }

            // 5. Swept Sphere-Pocket Back Arc (concave inner wall, ONLY when ball is inside pocket cavity)
            for (int aIdx = 0; aIdx < static_cast<int>(backArcs.size()); ++aIdx) {
                const auto& arc = backArcs[aIdx];
                const double rEff = arc.radius - R;
                if (rEff <= 1e-4) continue;

                const double dpx = ball.pos.x - arc.center.x;
                const double dpz = ball.pos.z - arc.center.z;
                const double distSq = dpx * dpx + dpz * dpz;
                const double cavityRad = arc.radius + R;
                if (distSq > cavityRad * cavityRad) continue; // Strictly ignore playing-surface balls

                const double bTerm = dpx * vx + dpz * vz;
                const double cTerm = distSq - rEff * rEff;

                double tHit = -1.0;
                Vec2 hitU{};
                if (cTerm < 0.0 && vSq > 1e-14) {
                    const double disc = bTerm * bTerm - vSq * cTerm;
                    if (disc >= 0.0) {
                        const double sqrtDisc = std::sqrt(disc);
                        const double t = (bTerm <= 0.0)
                            ? ((-bTerm + sqrtDisc) / vSq)
                            : ((-cTerm) / (bTerm + sqrtDisc));
                        if (t >= 0.0 && t <= best.t) {
                            Vec2 u = Vec2{dpx + vx * t, dpz + vz * t}.normalized();
                            if (u.dot(arc.outwardDir) >= arc.cosHalfAngle) {
                                tHit = t;
                                hitU = u;
                            }
                        }
                    }
                } else if (cTerm >= 0.0 && bTerm > kApproachEps * rEff) {
                    Vec2 u = Vec2{dpx, dpz}.normalized();
                    if (u.dot(arc.outwardDir) >= arc.cosHalfAngle) {
                        tHit = 0.0;
                        hitU = u;
                    }
                }

                if (tHit >= 0.0 && tHit <= best.t) {
                    if (best.kind == ToiKind::None || tHit < best.t) {
                        best.kind = ToiKind::BackArc;
                        best.t = tHit;
                        best.idxA = i;
                        best.idxB = aIdx;
                        best.normal = {-hitU.x, -hitU.z};
                    }
                }
            }
        }

        if (best.kind == ToiKind::None) {
            advanceAllActiveBalls(state, remaining);
            remaining = 0.0;
            break;
        }

        if (best.t > 1e-12) {
            advanceAllActiveBalls(state, best.t);
            remaining -= best.t;
        }

        const double eventTime = startSimTime + (dt - remaining);

        switch (best.kind) {
            case ToiKind::BallBall: {
                BallState& ba = state.balls[best.idxA];
                BallState& bb = state.balls[best.idxB];
                const double dx = bb.pos.x - ba.pos.x;
                const double dz = bb.pos.z - ba.pos.z;
                const double distSq = dx * dx + dz * dz;
                const double contactSq = contactDistSq(ba, bb, twoR);
                if (contactSq > 0.0 && distSq < contactSq) {
                    const double dist = std::sqrt(distSq);
                    const double nx = (dist > 1e-9) ? (dx / dist) : 1.0;
                    const double nz = (dist > 1e-9) ? (dz / dist) : 0.0;
                    const double corr = 0.5 * (std::sqrt(contactSq) - dist) + 1e-7;
                    ba.pos.x -= nx * corr;
                    ba.pos.z -= nz * corr;
                    bb.pos.x += nx * corr;
                    bb.pos.z += nz * corr;
                }
                resolveClusterImpact(state, best.idxA, best.idxB, eventTime, telemetry);
                // Two balls alone; or a brush past a group, which the group leaves still closing by a
                // hair (its balls curve apart, but stand here where they were). Nothing if they part.
                resolveBallBallImpulse(ba, bb, eventTime, telemetry);
                break;
            }
            case ToiKind::Rail: {
                BallState& ball = state.balls[best.idxA];
                const auto& rail = rails[best.idxB];
                const double signedDist = (ball.pos.x - rail.a.x) * rail.normal.x +
                                          (ball.pos.z - rail.a.z) * rail.normal.z;
                if (signedDist < R) {
                    const double pen = R - signedDist;
                    ball.pos.x += rail.normal.x * pen;
                    ball.pos.z += rail.normal.z * pen;
                }
                applyCushionImpulse(ball, rail.normal, ImpactType::BallCushion, -1,
                                    false, eventTime, telemetry);
                break;
            }
            case ToiKind::Knuckle: {
                BallState& ball = state.balls[best.idxA];
                const auto& k = knuckles[best.idxB];
                const double dx = ball.pos.x - k.center.x;
                const double dz = ball.pos.z - k.center.z;
                const double dist = std::sqrt(dx * dx + dz * dz);
                const Vec2 normal = (dist > 1e-9) ? Vec2{dx / dist, dz / dist} : best.normal;
                const double minDist = k.radius + R;
                if (dist < minDist) {
                    const double pen = minDist - dist;
                    ball.pos.x += normal.x * pen;
                    ball.pos.z += normal.z * pen;
                }
                applyCushionImpulse(ball, normal, ImpactType::BallJaw, k.pocketIndex,
                                    false, eventTime, telemetry);
                break;
            }
            case ToiKind::Throat: {
                BallState& ball = state.balls[best.idxA];
                const auto& wall = throats[best.idxB];
                const double signedDist = (ball.pos.x - wall.a.x) * wall.normal.x +
                                          (ball.pos.z - wall.a.z) * wall.normal.z;
                if (signedDist < R) {
                    const double pen = R - signedDist;
                    ball.pos.x += wall.normal.x * pen;
                    ball.pos.z += wall.normal.z * pen;
                }
                applyCushionImpulse(ball, wall.normal, ImpactType::BallJaw, wall.pocketIndex,
                                    false, eventTime, telemetry);
                break;
            }
            case ToiKind::BackArc: {
                BallState& ball = state.balls[best.idxA];
                const auto& arc = backArcs[best.idxB];
                const double dx = ball.pos.x - arc.center.x;
                const double dz = ball.pos.z - arc.center.z;
                const double dist = std::sqrt(dx * dx + dz * dz);
                const Vec2 u = (dist > 1e-9) ? Vec2{dx / dist, dz / dist} : Vec2{-best.normal.x, -best.normal.z};
                const double rEff = arc.radius - R;
                if (dist > rEff) {
                    const double pen = dist - rEff;
                    ball.pos.x -= u.x * pen;
                    ball.pos.z -= u.z * pen;
                }
                applyCushionImpulse(ball, {-u.x, -u.z}, ImpactType::BallJaw, arc.pocketIndex,
                                    true, eventTime, telemetry);
                break;
            }
            case ToiKind::PocketDrop: {
                captureBallInPocket(state.balls[best.idxA], best.idxB, eventTime, telemetry);
                break;
            }
            case ToiKind::None:
                break;
        }
    }

    if (remaining > 1e-12) {
        advanceAllActiveBalls(state, remaining);
    }

    state.simTime = startSimTime + dt;
    if (telemetry) {
        telemetry->simulatedSeconds += dt;
        telemetry->duration = telemetry->simulatedSeconds;
    }

    // Interleaved Gauss-Seidel overlap projection + fallback velocity resolution
    projectOverlaps(state, telemetry);

    // Smooth gravitational pocket drop animation & outer-table bounds check
    updatePocketsAndBounds(state, dt, telemetry);
    if (telemetry) {
        for (const auto& b : state.balls)
            if (b.id != kCueBallId && b.inTable && !b.pocketed && b.pos.z >= s.headStringZ)
                telemetry->pastHeadStringMask |= uint32_t{1} << b.id;
    }

    if (telemetry) watchJump(state, *telemetry, R);

    // Track touching-ball movement (WPBSA touching ball rule)
    if (telemetry && touchingBallId >= 0 && touchingBallId < kMaxBalls) {
        const auto& tb = state.balls[touchingBallId];
        const double dx = tb.pos.x - touchingInitPos.x;
        const double dz = tb.pos.z - touchingInitPos.z;
        if (dx * dx + dz * dz > 0.0004 * 0.0004 || tb.vel.lengthSq() > 0.005 * 0.005) {
            telemetry->touchingBallMoved = true;
        }
    }

    // NaN/Inf sanitizer + aligned rest snap
    sanitizeAndSleep(state);
}

void PhysicsSolver::advanceAllActiveBalls(TableState& state, double dt) const {
    if (dt <= 0.0) return;
    for (auto& b : state.balls) {
        if (!b.inTable || b.pocketed) continue;
        integrateBallCloth(b, dt);
    }
}

void PhysicsSolver::integrateBallCloth(BallState& ball, double dt) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double g = s.gravity;

    // Airborne (jump shot): ballistic flight, then bounces on the slate until it settles.
    for (int bounce = 0; bounce < 8 && dt > 0.0 && (ball.pos.y > R + kAirEps || ball.vel.y > 0.0); ++bounce) {
        const double h = std::max(0.0, ball.pos.y - R);
        const double vy = ball.vel.y;
        const double tLand = (vy + std::sqrt(vy * vy + 2.0 * g * h)) / g;
        const double tFly = std::min(dt, tLand);
        ball.pos.x += ball.vel.x * tFly;
        ball.pos.z += ball.vel.z * tFly;
        ball.pos.y = R + h + vy * tFly - 0.5 * g * tFly * tFly;
        ball.vel.y = vy - g * tFly;
        ball.orientation.integrate(ball.angVel, tFly);
        dt -= tFly;
        if (tLand > tFly) return; // Still in the air at the end of the interval

        // Landing: the slate's normal impulse plus Coulomb friction on the contact slip
        ball.pos.y = R;
        const double vIn = -ball.vel.y;
        const double vOut = s.eSlateBounce * vIn;
        ball.vel.y = vOut >= s.minHopSpeed ? vOut : 0.0;
        const double pn = vIn + ball.vel.y; // Normal impulse per unit mass
        const double ux = ball.vel.x + ball.angVel.z * R;
        const double uz = ball.vel.z - ball.angVel.x * R;
        const double uMag = std::sqrt(ux * ux + uz * uz);
        if (uMag > 1e-9) {
            const double dv = std::min(s.muSlide * pn, uMag / 3.5); // 3.5: slip change per unit dv
            const double dvx = -dv * ux / uMag, dvz = -dv * uz / uMag;
            ball.vel.x += dvx;
            ball.vel.z += dvz;
            ball.angVel.x += -(2.5 / R) * dvz;
            ball.angVel.z += (2.5 / R) * dvx;
        }
    }
    if (dt <= 0.0) return;

    // Advance position & visual quaternion (matches swept TOI linear motion over slice)
    ball.pos.x += ball.vel.x * dt;
    ball.pos.z += ball.vel.z * dt;
    ball.pos.y = R;
    ball.vel.y = 0.0;
    ball.orientation.integrate(ball.angVel, dt);

    // Bottom contact patch slip velocity: u = v + omega x (0, -R, 0) = (vx + wz*R, 0, vz - wx*R)
    const double ux = ball.vel.x + ball.angVel.z * R;
    const double uz = ball.vel.z - ball.angVel.x * R;
    const double uMag = std::sqrt(ux * ux + uz * uz);

    double remDt = dt;

    if (uMag > 1e-5) {
        // Exact analytical time to achieve pure roll: t_roll = 2 |u| / (7 * mu_s * g)
        const double tRoll = (2.0 * uMag) / (7.0 * s.muSlide * g);
        const double slideDt = std::min(remDt, tRoll);

        const double nx = ux / uMag;
        const double nz = uz / uMag;
        const double ax = -s.muSlide * g * nx;
        const double az = -s.muSlide * g * nz;

        ball.vel.x += ax * slideDt;
        ball.vel.z += az * slideDt;

        // Angular acceleration: alpha = ((0,-R,0) x (m*a)) / I = (5 / (2R)) * (-az, 0, ax)
        const double kAlpha = 2.5 / R;
        ball.angVel.x += (-kAlpha * az) * slideDt;
        ball.angVel.z += (kAlpha * ax) * slideDt;

        remDt -= slideDt;
    }

    if (remDt > 1e-12) {
        // Pure rolling phase: enforce exact rolling coupling & apply rolling resistance
        const double speed = std::sqrt(ball.vel.x * ball.vel.x + ball.vel.z * ball.vel.z);
        const double decel = s.muRoll * g * remDt;
        if (speed <= decel) {
            ball.vel.x = 0.0;
            ball.vel.z = 0.0;
            ball.angVel.x = 0.0;
            ball.angVel.z = 0.0;
        } else {
            const double scale = (speed - decel) / speed;
            ball.vel.x *= scale;
            ball.vel.z *= scale;
            ball.angVel.x = ball.vel.z / R;
            ball.angVel.z = -ball.vel.x / R;
        }
    }

    applyPocketEdgeSlope(ball, dt);

    // Vertical spin (side / english) decay on cloth
    if (std::abs(ball.angVel.y) > 1e-6) {
        const double spinDecel = (2.5 * s.muSpin * g / R) * dt;
        if (std::abs(ball.angVel.y) <= spinDecel) {
            ball.angVel.y = 0.0;
        } else {
            ball.angVel.y -= std::copysign(spinDecel, ball.angVel.y);
        }
    }
}

double PhysicsSolver::pocketEdgeAccel(const BallState& ball, Vec2* towardHole) const {
    const TableSpec& s = geom_.spec();
    const double rho = s.pocketEdgeRadius;
    if (rho <= 0.0 || !ball.inTable || ball.pocketed || isAirborne(ball, s.ballRadius)) return 0.0;
    for (const auto& p : geom_.pockets()) {
        const double dx = ball.pos.x - p.dropCenter.x;
        const double dz = ball.pos.z - p.dropCenter.z;
        const double rTop = p.dropRadius + rho; // Where the flat slate starts to curve down
        const double dSq = dx * dx + dz * dz;
        if (dSq >= rTop * rTop) continue;
        const double d = std::sqrt(dSq);
        if (d <= 1e-9) return 0.0; // Over the hole: the drop check takes it
        // The ball rests on the edge's curve (radius rho); the contact normal leans toward the
        // hole by theta, with sin(theta) = (rTop - d) / (R + rho). Rolling down a slope of
        // theta, a solid ball's horizontal acceleration is (5/7) g sin(theta) cos(theta).
        const double sinT = std::min(1.0, (rTop - d) / (s.ballRadius + rho));
        const double cosT = std::sqrt(std::max(0.0, 1.0 - sinT * sinT));
        if (towardHole) *towardHole = {-dx / d, -dz / d};
        return (5.0 / 7.0) * s.gravity * sinT * cosT;
    }
    return 0.0;
}

bool PhysicsSolver::slidesOffPocketEdge(const BallState& ball) const {
    const TableSpec& s = geom_.spec();
    return pocketEdgeAccel(ball) > s.muRoll * s.gravity;
}

void PhysicsSolver::applyPocketEdgeSlope(BallState& ball, double dt) const {
    if (dt <= 0.0) return;
    Vec2 dir{};
    const double a = pocketEdgeAccel(ball, &dir);
    if (a <= 0.0) return;
    const double R = geom_.spec().ballRadius;
    const double dvx = a * dt * dir.x, dvz = a * dt * dir.z;
    ball.vel.x += dvx;
    ball.vel.z += dvz;
    // Rolling contact: the spin follows the speed it gains on the curve
    ball.angVel.x += dvz / R;
    ball.angVel.z -= dvx / R;
}

bool PhysicsSolver::resolveBallBallImpulse(BallState& a, BallState& b, double simTime,
                                           ShotTelemetry* telemetry) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double m = s.ballMass;
    const double I = s.ballInertia();

    const double dx = b.pos.x - a.pos.x;
    const double dz = b.pos.z - a.pos.z;
    const double dist = std::sqrt(dx * dx + dz * dz);
    const Vec3 n = (dist > 1e-9) ? Vec3{dx / dist, 0.0, dz / dist} : Vec3{1.0, 0.0, 0.0};

    // Contact point relative velocity (A relative to B):
    // v_rel = (vA + wA x (R*n)) - (vB + wB x (-R*n))
    const Vec3 rA = n * R;
    const Vec3 rB = -n * R;
    const Vec3 vRel = (a.vel + a.angVel.cross(rA)) - (b.vel + b.angVel.cross(rB));
    const double vn = vRel.dot(n);
    if (vn <= kApproachEps) return false;

    // Normal elastic impulse
    const double jn = 0.5 * m * (1.0 + s.eBallBall) * vn;
    a.vel.x -= (jn / m) * n.x;
    a.vel.z -= (jn / m) * n.z;
    b.vel.x += (jn / m) * n.x;
    b.vel.z += (jn / m) * n.z;

    // Tangential Coulomb friction impulse (produces Cut-Induced Throw & Spin-Induced Throw)
    const Vec3 vt = vRel - n * vn;
    const double vtMag = vt.length();
    if (vtMag > 1e-6) {
        const Vec3 tDir = vt / vtMag;
        const double jt = std::min(s.muBallBall(vtMag) * jn, (m / 7.0) * vtMag);
        const Vec3 jVec = tDir * jt;

        // Horizontal linear velocity throw (slate absorbs vertical reaction)
        a.vel.x -= jVec.x / m;
        a.vel.z -= jVec.z / m;
        b.vel.x += jVec.x / m;
        b.vel.z += jVec.z / m;

        // Spin gearing torque
        a.angVel += rA.cross(-jVec) / I;
        b.angVel += rB.cross(jVec) / I;
    }

    if (telemetry) {
        if (telemetry->firstHitBallId == -1) {
            if (a.id == kCueBallId) telemetry->firstHitBallId = b.id;
            else if (b.id == kCueBallId) telemetry->firstHitBallId = a.id;
        }
        if (jn > 0.002) {
            const Vec3 mid{(a.pos.x + b.pos.x) * 0.5, R, (a.pos.z + b.pos.z) * 0.5};
            telemetry->events.push_back(ImpactEvent{
                ImpactType::BallBall, simTime, a.id, b.id, jn, mid
            });
        }
    }
    return true;
}

// Ball-cushion impact after Mathavan, Jackson & Parkin (2010), "A theoretical analysis of
// billiard ball dynamics under cushion impacts". The cushion touches the ball at the nose,
// a height h above the centre, so its push points away from the rail and down into the slate.
// The impact is integrated in small normal-impulse steps with Coulomb friction at both the
// nose (muCushion) and the slate (muSlide), so spin, the rebound angle and the post-impact
// slide come out of the contact mechanics instead of a fixed rule. Compression runs until the
// nose stops closing; restitution then returns e^2 of the compression work (Stronge's energetic
// coefficient), so the impact only dissipates (to within one step's friction overshoot).
// Bounded step count, no allocation, deterministic.
double PhysicsSolver::resolveNoseImpact(BallState& ball, const Vec3& n, double h, double rh, double e) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double m = s.ballMass;
    const double I = s.ballInertia();
    const double muW = s.muCushion;
    const double muS = s.muSlide;
    const Vec3 up{0.0, 1.0, 0.0};

    const Vec3 rI = n * (-rh) + up * h;           // Nose contact, relative to the centre
    const Vec3 nI = (n * rh - up * h) * (1.0 / R); // Cushion push direction (into the ball)
    const Vec3 rC{0.0, -R, 0.0};                    // Slate contact
    const double kStick = m / 3.5;                  // Impulse that stops a contact slip (solid sphere)

    Vec3 v = ball.vel;
    Vec3 w = ball.angVel;
    auto approachSpeed = [&]() { return -(v + w.cross(rI)).dot(nI); };

    const double a0 = approachSpeed();
    if (a0 <= kApproachEps) return 0.0;
    // Frictionless, the approach speed falls by exactly dP/m per step, so compression takes
    // kSteps steps; friction only bends the spin and tangential velocity. 48 steps match a
    // 400-step reference to well under 1% on speed and angle at a tenth of the cost.
    constexpr int kSteps = 48;
    const double dP = m * a0 / kSteps;

    double total = 0.0, workComp = 0.0, workRest = 0.0;
    bool compressing = true;
    for (int i = 0; i < 8 * kSteps; ++i) {
        const double aBefore = approachSpeed();
        double step = dP;
        bool last = false;
        if (!compressing && aBefore < 0.0) {
            // Size the final step to return exactly e^2 of the compression work:
            // work(step) ~= sep * step + step^2 / (2m), with sep = -aBefore.
            const double remaining = e * e * workComp - workRest;
            const double sep = -aBefore;
            const double need = m * (-sep + std::sqrt(sep * sep + 2.0 * std::max(remaining, 0.0) / m));
            if (need <= dP) {
                step = need;
                last = true;
            }
        }
        // Friction at the nose, in the contact's tangent plane
        const Vec3 vI = v + w.cross(rI);
        const Vec3 sI = vI - nI * vI.dot(nI);
        const double sIm = sI.length();
        Vec3 fI{};
        if (sIm > 1e-9) fI = sI * (-std::min(muW * step, kStick * sIm) / sIm);
        // The slate holds the ball down: its normal impulse cancels the vertical push
        const double dPC = std::max(0.0, step * (h / R) - fI.y);
        const Vec3 vC = v + w.cross(rC);
        const Vec3 sC{vC.x, 0.0, vC.z};
        const double sCm = sC.length();
        Vec3 fC{};
        if (sCm > 1e-9) fC = sC * (-std::min(muS * dPC, kStick * sCm) / sCm);

        const Vec3 jI = nI * step + fI;
        const Vec3 jC = up * dPC + fC;
        v += (jI + jC) * (1.0 / m);
        v.y = 0.0; // The ball stays on the slate through the impact
        w += (rI.cross(jI) + rC.cross(jC)) * (1.0 / I);
        total += step;

        const double aAfter = approachSpeed();
        if (compressing) {
            if (aAfter > 0.0) {
                workComp += 0.5 * (aBefore + aAfter) * step;
            } else {
                // Split the step at the moment the nose stops closing
                const double frac = aBefore > 0.0 ? aBefore / (aBefore - aAfter) : 0.0;
                workComp += 0.5 * aBefore * frac * step;
                workRest += 0.5 * (-aAfter) * (1.0 - frac) * step;
                compressing = false;
            }
        } else {
            workRest -= 0.5 * (aBefore + aAfter) * step; // Separating: approach speed < 0
        }
        // Finish once the work is returned and the nose is opening: slate friction on a
        // heavily spun ball can pull it back toward the rail mid-restitution.
        if (!compressing && aAfter < 0.0 && (last || workRest >= e * e * workComp)) break;
    }
    // Never leave the ball closing on the rail (the step cap or a spin-dominated contact)
    const double vOut = v.dot(n);
    if (vOut < 0.0) v -= n * vOut;
    ball.vel = v;
    ball.angVel = w;
    // Report the impulse a clean impact would carry: the step cap must not inflate audio/rules
    return std::min(total, m * a0 * (1.0 + e));
}

void PhysicsSolver::applyCushionImpulse(BallState& ball, const Vec2& normal,
                                        ImpactType impactType, int pocketIdx,
                                        bool isBackLiner, double simTime,
                                        ShotTelemetry* telemetry) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double m = s.ballMass;

    const Vec3 n{normal.x, 0.0, normal.z};

    // Closing speed into cushion (> 0 when moving toward rail)
    const double vn = -(ball.vel.x * n.x + ball.vel.z * n.z);
    if (vn <= kApproachEps) return;

    // Cushion nose height above ball equator (0.70 * D => h = 0.40 * R)
    const double h = std::clamp(s.cushionHeight - R, 0.0, 0.40 * R);
    const double rh = std::sqrt(std::max(0.0, R * R - h * h));

    // Effective normal restitution (slightly softer at extreme velocity; heavily damped leather back-liner)
    double eEff = 0.35;
    if (!isBackLiner) {
        const double speedFactor = std::clamp(1.0 - 0.015 * vn, 0.95, 1.0);
        eEff = s.eCushion * speedFactor;
    }

    double jn = 0.0; // Normal impulse magnitude, for telemetry and audio
    if (isBackLiner) {
        // Leather back-liner: a dead, purely normal knock
        jn = m * (1.0 + eEff) * vn;
        ball.vel.x += (jn / m) * n.x;
        ball.vel.z += (jn / m) * n.z;
    } else {
        const double vyKeep = ball.vel.y; // A jumping ball keeps its vertical motion
        jn = resolveNoseImpact(ball, n, h, rh, eEff);
        ball.vel.y = vyKeep;
    }
    if (telemetry) {
        if (!isBackLiner && jn > 1e-4) {
            if (ball.id != kCueBallId && ball.id > 0 && ball.id < 32) {
                telemetry->objectBallsHitRailMask |= (uint32_t{1} << ball.id);
            }
            if (telemetry->firstHitBallId != -1) {
                telemetry->cushionHitAfterFirstContact = true;
            }
        }
        if (jn > 0.002) {
            telemetry->events.push_back(ImpactEvent{
                impactType, simTime, ball.id, pocketIdx, jn, ball.pos
            });
        }
    }
}

void PhysicsSolver::projectOverlaps(TableState& state, ShotTelemetry* telemetry) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double twoR = 2.0 * R;

    const auto& rails = geom_.rails();
    const auto& knuckles = geom_.knuckles();
    const auto& throats = geom_.throatWalls();
    const auto& backArcs = geom_.pocketBackArcs();

    for (int pass = 0; pass < kMaxProjectionPasses; ++pass) {
        double maxPen = 0.0;

        // (a) Ball-ball separation + fallback velocity resolution
        for (int i = 0; i < kMaxBalls; ++i) {
            BallState& a = state.balls[i];
            if (!a.inTable || a.pocketed) continue;

            for (int j = i + 1; j < kMaxBalls; ++j) {
                BallState& b = state.balls[j];
                if (!b.inTable || b.pocketed) continue;

                const double dx = b.pos.x - a.pos.x;
                const double dz = b.pos.z - a.pos.z;
                const double distSq = dx * dx + dz * dz;
                const double contactSq = contactDistSq(a, b, twoR);
                if (contactSq <= 0.0 || distSq >= contactSq) continue;

                const double dist = std::sqrt(distSq);
                const double nx = (dist > 1e-9) ? (dx / dist) : 1.0;
                const double nz = (dist > 1e-9) ? (dz / dist) : 0.0;
                const double overlap = std::sqrt(contactSq) - dist;
                maxPen = std::max(maxPen, overlap);

                const double corr = 0.5 * overlap + 1e-7;
                a.pos.x -= nx * corr;
                a.pos.z -= nz * corr;
                b.pos.x += nx * corr;
                b.pos.z += nz * corr;

                resolveBallBallImpulse(a, b, state.simTime, telemetry);
            }
        }

        // (b)-(e) Walls, knuckles, throat walls & concave pocket back arcs
        for (auto& b : state.balls) {
            if (!b.inTable || b.pocketed) continue;
            if (b.pos.y - R > s.railTopY) continue; // Jumped clear of the cushions

            // (b) Straight rail segments (NO -R lower cutoff: prevents rail-cluster skipping)
            for (const auto& rail : rails) {
                const Vec2 ab = rail.b - rail.a;
                const double lenSq = ab.lengthSq();
                if (lenSq < 1e-12) continue;

                const Vec2 ap{b.pos.x - rail.a.x, b.pos.z - rail.a.z};
                const double proj = ap.dot(ab) / lenSq;
                if (proj < 0.0 || proj > 1.0) continue;

                const double signedDist = ap.dot(rail.normal);
                if (signedDist < R) {
                    const double pen = R - signedDist;
                    maxPen = std::max(maxPen, pen);
                    b.pos.x += rail.normal.x * pen;
                    b.pos.z += rail.normal.z * pen;
                    applyCushionImpulse(b, rail.normal, ImpactType::BallCushion, -1,
                                        false, state.simTime, telemetry);
                }
            }

            // (c) Circular pocket knuckles
            for (const auto& k : knuckles) {
                const double dx = b.pos.x - k.center.x;
                const double dz = b.pos.z - k.center.z;
                const double minDist = k.radius + R;
                const double distSq = dx * dx + dz * dz;
                if (distSq < minDist * minDist) {
                    const double dist = std::sqrt(distSq);
                    const Vec2 normal = (dist > 1e-9) ? Vec2{dx / dist, dz / dist} : Vec2{1.0, 0.0};
                    const double pen = minDist - dist;
                    maxPen = std::max(maxPen, pen);
                    b.pos.x += normal.x * pen;
                    b.pos.z += normal.z * pen;
                    applyCushionImpulse(b, normal, ImpactType::BallJaw, k.pocketIndex,
                                        false, state.simTime, telemetry);
                }
            }

            // (d) Angled jaw throat walls
            for (const auto& wall : throats) {
                const Vec2 ab = wall.b - wall.a;
                const double lenSq = ab.lengthSq();
                if (lenSq < 1e-12) continue;

                const Vec2 ap{b.pos.x - wall.a.x, b.pos.z - wall.a.z};
                const double proj = ap.dot(ab) / lenSq;
                if (proj < 0.0 || proj > 1.0) continue;

                const double signedDist = ap.dot(wall.normal);
                if (signedDist < R && signedDist > -R) {
                    const double pen = R - signedDist;
                    maxPen = std::max(maxPen, pen);
                    b.pos.x += wall.normal.x * pen;
                    b.pos.z += wall.normal.z * pen;
                    applyCushionImpulse(b, wall.normal, ImpactType::BallJaw, wall.pocketIndex,
                                        false, state.simTime, telemetry);
                }
            }

            // (e) Concave pocket back-liner arcs (strictly guarded to pocket cavity interior)
            for (const auto& arc : backArcs) {
                const double rEff = arc.radius - R;
                if (rEff <= 1e-4) continue;

                const double dx = b.pos.x - arc.center.x;
                const double dz = b.pos.z - arc.center.z;
                const double distSq = dx * dx + dz * dz;
                const double outerBound = arc.radius + R;
                if (distSq <= rEff * rEff || distSq > outerBound * outerBound) continue;

                const double dist = std::sqrt(distSq);
                const Vec2 u{dx / dist, dz / dist};
                if (u.dot(arc.outwardDir) < arc.cosHalfAngle) continue;

                const double pen = dist - rEff;
                maxPen = std::max(maxPen, pen);
                b.pos.x -= u.x * pen;
                b.pos.z -= u.z * pen;
                applyCushionImpulse(b, {-u.x, -u.z}, ImpactType::BallJaw, arc.pocketIndex,
                                    true, state.simTime, telemetry);
            }
        }

        if (maxPen < 1e-6) break;
    }
}

void PhysicsSolver::captureBallInPocket(BallState& ball, int pocketIdx, double simTime,
                                        ShotTelemetry* telemetry) const {
    if (ball.pocketed) return;
    const TableSpec& s = geom_.spec();

    ball.pocketed = true;
    ball.pocketIndex = pocketIdx;
    ball.dropAnim = 0.0;
    ball.pocketEntryVel = ball.vel; // Preserve genuine momentum into smooth gravitational drop
    ball.vel.y = 0.0;

    const double entrySpeed = ball.pocketEntryVel.length();
    if (telemetry) {
        if (ball.id == kCueBallId) {
            telemetry->cueBallPocketed = true;
        } else {
            telemetry->pocketedBallIds.push_back(ball.id);
        }
        telemetry->events.push_back(ImpactEvent{
            ImpactType::BallPocketed, simTime, ball.id, pocketIdx,
            entrySpeed * s.ballMass, ball.pos
        });
    }
}

void PhysicsSolver::updatePocketsAndBounds(TableState& state, double dt,
                                           ShotTelemetry* telemetry) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double halfOuterW = 0.5 * s.outerWidth;
    const double halfOuterL = 0.5 * s.outerLength;

    for (auto& b : state.balls) {
        if (!b.inTable) continue;

        if (!b.pocketed && !isAirborne(b, R)) {
            for (const auto& p : geom_.pockets()) {
                const double dx = b.pos.x - p.dropCenter.x;
                const double dz = b.pos.z - p.dropCenter.z;
                if (dx * dx + dz * dz <= p.dropRadius * p.dropRadius) {
                    captureBallInPocket(b, p.index, state.simTime, telemetry);
                    break;
                }
            }
        }

        if (!b.pocketed) {
            // Sanity bound: never silently teleport-pocket an off-table ball; flag ballOffTable instead
            // A ball that jumped the cushions is off the table once it is over the rail.
            // Its centre is past the cushion line and its underside above the cushion nose, away
            // from the pocket mouths (where it may still drop in).
            bool overRail = b.pos.y - R > s.cushionHeight &&
                            (std::abs(b.pos.x) > s.halfWidth() || std::abs(b.pos.z) > s.halfLength());
            for (const auto& p : geom_.pockets()) {
                const double dx = b.pos.x - p.dropCenter.x, dz = b.pos.z - p.dropCenter.z;
                const double near = p.dropRadius + 2.0 * R;
                if (dx * dx + dz * dz < near * near) overRail = false;
            }
            if (overRail || std::abs(b.pos.x) > halfOuterW || std::abs(b.pos.z) > halfOuterL) {
                if (telemetry) {
                    telemetry->ballOffTable = true;
                    telemetry->offTableMask |= uint32_t{1} << b.id;
                }
                b.vel = {0.0, 0.0, 0.0};
                b.angVel = {0.0, 0.0, 0.0};
                b.pos.x = std::clamp(b.pos.x, -(s.halfWidth() - R), +(s.halfWidth() - R));
                b.pos.z = std::clamp(b.pos.z, -(s.halfLength() - R), +(s.halfLength() - R));
                b.pos.y = R;
            }
            continue;
        }

        // Smooth gravitational pocket drop preserving horizontal entry momentum
        if (b.dropAnim < 1.0) {
            b.vel.y -= s.gravity * dt;
            b.pos.y += b.vel.y * dt;

            if (b.pocketIndex >= 0 && b.pocketIndex < 6) {
                const auto& p = geom_.pockets()[b.pocketIndex];
                const Vec2& dc = p.dropCenter;
                const double damp = dm::exp(-10.0 * dt);
                b.vel.x = b.vel.x * damp + (dc.x - b.pos.x) * 6.0 * dt;
                b.vel.z = b.vel.z * damp + (dc.z - b.pos.z) * 6.0 * dt;
                b.pos.x += b.vel.x * dt;
                b.pos.z += b.vel.z * dt;

                // Keep falling ball cleanly inside the pocket well liner
                const double maxWellR = std::max(0.005, p.dropRadius - 0.15 * R);
                const double wx = b.pos.x - dc.x;
                const double wz = b.pos.z - dc.z;
                const double wDistSq = wx * wx + wz * wz;
                if (wDistSq > maxWellR * maxWellR) {
                    const double wDist = std::sqrt(wDistSq);
                    const double scale = maxWellR / wDist;
                    b.pos.x = dc.x + wx * scale;
                    b.pos.z = dc.z + wz * scale;
                    b.vel.x *= 0.4;
                    b.vel.z *= 0.4;
                }
            }

            b.orientation.integrate(b.angVel, dt);
            b.angVel *= dm::exp(-6.0 * dt);

            b.dropAnim = std::clamp((R - b.pos.y) / kDropDepth, 0.0, 1.0);
            if (b.dropAnim >= 1.0) {
                b.dropAnim = 1.0;
                b.pos.y = R - kDropDepth;
                b.vel = {0.0, 0.0, 0.0};
                b.angVel = {0.0, 0.0, 0.0};
            }
        }
    }
}

void PhysicsSolver::sanitizeAndSleep(TableState& state) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;

    if (!std::isfinite(state.simTime)) {
        state.simTime = 0.0;
    }

    for (auto& b : state.balls) {
        if (!isFiniteVec3(b.pos)) {
            b.pos = {0.0, R, 0.0};
            b.vel = {0.0, 0.0, 0.0};
            b.angVel = {0.0, 0.0, 0.0};
        }
        if (!isFiniteVec3(b.vel)) b.vel = {0.0, 0.0, 0.0};
        if (!isFiniteVec3(b.angVel)) b.angVel = {0.0, 0.0, 0.0};
        if (!isFiniteVec3(b.pocketEntryVel)) b.pocketEntryVel = {0.0, 0.0, 0.0};
        if (!isFiniteQuat(b.orientation)) b.orientation = {1.0, 0.0, 0.0, 0.0};
        if (!std::isfinite(b.dropAnim)) b.dropAnim = b.pocketed ? 1.0 : 0.0;

        if (!b.inTable || b.pocketed) continue;
        if (b.pos.y < R) b.pos.y = R;
        if (isAirborne(b, R)) continue; // Jump shot in flight

        b.pos.y = R;
        b.vel.y = 0.0;

        // A ball the pocket edge pulls harder than rolling resistance holds is never put to
        // sleep: it keeps gathering speed down the curve, however slowly it starts.
        if (b.vel.lengthSq() < kRestLinearSpeed * kRestLinearSpeed &&
            b.angVel.lengthSq() < kRestAngularSpeed * kRestAngularSpeed && !slidesOffPocketEdge(b)) {
            b.vel = {0.0, 0.0, 0.0};
            b.angVel = {0.0, 0.0, 0.0};
        }
    }
}

AimPreview PhysicsSolver::computeAimPreview(const TableState& state, double aimYaw) const {
    AimPreview preview{};
    const auto& cue = state.cueBall();
    if (!cue.inTable || cue.pocketed) return preview;

    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const Vec2 origin{cue.pos.x, cue.pos.z};
    const Vec2 dir{dm::sin(aimYaw), -dm::cos(aimYaw)};
    preview.cueStart = origin;

    double bestT = 10.0;
    double bestTouchBTerm = 0.0;
    int hitBallId = -1;

    // 1. Ray vs inflated spheres (radius = 2*R) for all active object balls
    const double twoR = 2.0 * R;
    const double twoRSq = twoR * twoR;
    for (const auto& b : state.balls) {
        if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
        Vec2 oc{origin.x - b.pos.x, origin.z - b.pos.z};
        const double bTerm = oc.dot(dir);
        if (bTerm >= 0.0) continue; // Aiming away or perpendicular to ball

        const double cTerm = oc.lengthSq() - twoRSq;
        if (cTerm <= 0.0) {
            // Touching ball aimed INTO -> immediate contact at t = 0
            if (bestT > 0.0 || bTerm < bestTouchBTerm) {
                bestT = 0.0;
                bestTouchBTerm = bTerm;
                hitBallId = b.id;
            }
            continue;
        }

        const double disc = bTerm * bTerm - cTerm;
        if (disc < 0.0) continue;
        const double t = -bTerm - std::sqrt(disc);
        if (t >= 0.0 && t < bestT) {
            bestT = t;
            hitBallId = b.id;
        }
    }

    // 2. Ray vs straight rails (offset inward by R)
    double bestWallT = bestT;
    auto checkSegmentWall = [&](const Vec2& segA, const Vec2& segB, const Vec2& normal) {
        const double denom = dir.dot(normal);
        if (denom >= -1e-7) return; // Moving away or parallel
        const Vec2 aOff = segA + normal * R;
        const double t = (aOff - origin).dot(normal) / denom;
        if (t > 1e-5 && t < bestWallT) {
            const Vec2 hitP = origin + dir * t;
            const Vec2 ab = segB - segA;
            const double lenSq = ab.lengthSq();
            if (lenSq > 1e-12) {
                const double proj = (hitP - segA).dot(ab) / lenSq;
                if (proj >= 0.0 && proj <= 1.0) {
                    bestWallT = t;
                }
            }
        }
    };

    for (const auto& rail : geom_.rails()) {
        checkSegmentWall(rail.a, rail.b, rail.normal);
    }

    // 3. Ray vs angled pocket throat walls (offset inward by R)
    for (const auto& wall : geom_.throatWalls()) {
        checkSegmentWall(wall.a, wall.b, wall.normal);
    }

    // 4. Ray vs curved knuckles (inflated by R)
    for (const auto& k : geom_.knuckles()) {
        const double rad = k.radius + R;
        const Vec2 oc = origin - k.center;
        const double bTerm = oc.dot(dir);
        const double cTerm = oc.lengthSq() - rad * rad;
        if (bTerm >= 0.0 || cTerm <= 0.0) continue;
        const double disc = bTerm * bTerm - cTerm;
        if (disc < 0.0) continue;
        const double t = -bTerm - std::sqrt(disc);
        if (t > 1e-5 && t < bestWallT) {
            bestWallT = t;
        }
    }

    if (hitBallId != -1 && bestT <= bestWallT) {
        preview.hitBall = true;
        preview.hitBallId = hitBallId;
        preview.distance = bestT;
        preview.ghostCenter = origin + dir * bestT;
        const auto& obj = state.balls[hitBallId];
        Vec2 objDir{obj.pos.x - preview.ghostCenter.x, obj.pos.z - preview.ghostCenter.z};
        preview.objectTargetDir = objDir.normalized();

        // Cue ball 90-degree stun tangent direction (choose the half-plane aligned with `dir`)
        Vec2 tang1{-preview.objectTargetDir.z, preview.objectTargetDir.x};
        Vec2 tang2{preview.objectTargetDir.z, -preview.objectTargetDir.x};
        preview.cueTangentDir = (tang1.dot(dir) >= 0.0) ? tang1 : tang2;
    } else if (bestWallT < 9.9) {
        preview.hitCushion = true;
        preview.distance = bestWallT;
        preview.ghostCenter = origin + dir * bestWallT;
    } else {
        preview.distance = 3.0;
        preview.ghostCenter = origin + dir * 3.0;
    }

    return preview;
}

AimPreview PhysicsSolver::computeAimPreview(const TableState& state, const ShotInput& shot) const {
    AimPreview preview = computeAimPreview(state, shot.aimYaw);
    if (!preview.hitBall) return preview;

    // Strike the full table first so the minimum-elevation clamp sees every ball, then keep only
    // the cue ball and the target: the preview asks where that one contact sends them.
    TableState sim = state;
    applyCueStrike(sim, CueRoom(geom_.spec(), state, shot.aimYaw).holdFirm(shot, geom_.spec().maxCueSpeed).shot); // A miscue is not given away
    const int target = preview.hitBallId;
    for (auto& b : sim.balls) {
        if (b.id != kCueBallId && b.id != target) b.inTable = false;
    }

    constexpr int kMaxSteps = 240 * 4; // 4 s: a slow roll across the table
    const double twoR = 2.0 * geom_.spec().ballRadius;
    const BallState& cue = sim.cueBall();
    const BallState& obj = sim.balls[target];
    const Vec2 objStart{state.balls[target].pos.x, state.balls[target].pos.z};
    const Vec2 launch = Vec2{cue.vel.x, cue.vel.z}.normalized();
    for (int i = 0; i < kMaxSteps; ++i) {
        const Vec2 p0{cue.pos.x, cue.pos.z};
        const Vec2 v0{cue.vel.x, cue.vel.z};
        stepInterval(sim, kFixedDt, nullptr, -1, {});
        if (!cue.inTable || cue.pocketed) return preview;
        const Vec2 objVel{obj.vel.x, obj.vel.z};
        if (objVel.lengthSq() > 1e-10) {
            // Contact happened inside this step. Over 1/240 s the cue ball's path is straight to
            // well under 0.1 mm, so solve |p0 + v0 t - objStart| = 2R for the contact position.
            const Vec2 d = p0 - objStart;
            const double a = v0.dot(v0), b = d.dot(v0), c = d.dot(d) - twoR * twoR;
            double t = 0.0;
            if (a > 1e-12 && c > 0.0) t = std::max(0.0, (-b - std::sqrt(std::max(0.0, b * b - a * c))) / a);
            preview.ghostCenter = p0 + v0 * t;
            preview.distance = (preview.ghostCenter - preview.cueStart).length();
            // The object ball leaves along the line of centres plus the throw
            preview.objectTargetDir = objVel.normalized();
            const Vec2 cueVel{cue.vel.x, cue.vel.z};
            const Vec2 normal = (objStart - preview.ghostCenter).normalized();
            if (cueVel.lengthSq() > 1e-10 && cueVel.normalized().dot(normal) < 0.999) {
                preview.cueTangentDir = cueVel.normalized();
            } else {
                // Full ball or stopped cue ball: keep the 90-degree tangent on the travel side.
                const Vec2 t1{-normal.z, normal.x};
                preview.cueTangentDir = (t1.dot(v0) >= 0.0) ? t1 : Vec2{-t1.x, -t1.z};
            }
            return preview;
        }
        // A cushion before the ball makes it a bank shot: the aim line stays geometric.
        if (Vec2{cue.vel.x, cue.vel.z}.dot(launch) < 0.5 * Vec2{cue.vel.x, cue.vel.z}.length()) break;
        if (cue.vel.lengthSq() < kRestLinearSpeed * kRestLinearSpeed &&
            cue.angVel.lengthSq() < kRestAngularSpeed * kRestAngularSpeed) {
            break; // Stopped short
        }
    }
    return preview;
}

TableState PhysicsSolver::interpolate(const TableState& prev, const TableState& curr, double alpha) {
    const double t = std::clamp(alpha, 0.0, 1.0);
    TableState out = curr;
    out.simTime = prev.simTime + t * (curr.simTime - prev.simTime);

    constexpr double kMaxLerpDistSq = 0.25 * 0.25; // Snap guard for respots/teleports
    for (int i = 0; i < kMaxBalls; ++i) {
        const BallState& a = prev.balls[i];
        const BallState& b = curr.balls[i];
        if (a.inTable != b.inTable) continue;
        if (a.pocketed && !b.pocketed) continue;

        const Vec3 delta = b.pos - a.pos;
        if (delta.lengthSq() > kMaxLerpDistSq) continue;

        BallState& dst = out.balls[i];
        dst.pos = a.pos + delta * t;
        dst.dropAnim = a.dropAnim + t * (b.dropAnim - a.dropAnim);
        dst.orientation = Quat::slerp(a.orientation, b.orientation, t);
    }

    return out;
}

} // namespace snooker
