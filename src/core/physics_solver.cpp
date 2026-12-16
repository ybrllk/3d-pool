#include "core/physics_solver.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace snooker {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kRestLinearSpeed = 0.0025;   // m/s
constexpr double kRestAngularSpeed = 0.08;    // rad/s
constexpr double kTipRestitution = 0.72;      // Standard Elk Master / layered leather snooker tip
} // namespace

PhysicsSolver::PhysicsSolver(const TableGeometry& geometry) : geom_(geometry) {}

void PhysicsSolver::applyCueStrike(TableState& state, const ShotInput& shot,
                                   std::vector<ImpactEvent>* eventsOut) const {
    BallState& cue = state.cueBall();
    if (!cue.inTable || cue.pocketed) return;

    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double m = s.ballMass;
    const double M = s.cueMass;
    const double I = s.ballInertia();

    // Clamp tip offset inside safe non-miscue circle (<= 0.75 R)
    double ox = shot.tipOffsetX;
    double oy = shot.tipOffsetY;
    double offsetLen = std::sqrt(ox * ox + oy * oy);
    if (offsetLen > 0.75) {
        ox *= 0.75 / offsetLen;
        oy *= 0.75 / offsetLen;
    }

    const double a = ox * R; // + = right side
    const double b = oy * R; // + = topspin, - = screw/backspin

    // Enforce minimum legal cue elevation over cushions / blocking balls
    const double minElev = geom_.computeMinCueElevationDeg(state, shot.aimYaw);
    const double elevDeg = std::clamp(std::max(shot.elevationDeg, minElev), 0.0, 60.0);
    const double theta = elevDeg * (kPi / 180.0);

    // Cue squirt (deflection opposite to horizontal tip offset)
    const double squirtYaw = -s.squirtFactor * ox;
    const double launchYaw = shot.aimYaw + squirtYaw;

    const Vec3 aimDir{std::sin(launchYaw), 0.0, -std::cos(launchYaw)};
    const Vec3 right{std::cos(launchYaw), 0.0, std::sin(launchYaw)};
    const Vec3 up{0.0, 1.0, 0.0};

    const double vCue = std::clamp(shot.cueSpeed, 0.05, s.maxCueSpeed);

    // Rigid-body cue-tip impulse (Alciatore / Marlow formulation)
    const double denom = 1.0 + (m / M) + (2.5 / (R * R)) * (a * a + b * b);
    const double impulse = ((1.0 + kTipRestitution) * m * vCue) / denom;

    // Linear launch velocity on the horizontal slate
    const double vHoriz = (impulse * std::cos(theta)) / m;
    cue.vel = aimDir * vHoriz;
    cue.vel.y = 0.0;

    // Exact 3D angular velocity from tip contact point c x (J * d_cue) / I
    // Contact point lies on the back hemisphere of the cue ball facing the cue tip
    const double cz = std::sqrt(std::max(0.0, R * R - a * a - b * b));
    const Vec3 contact = aimDir * (-cz) + right * a + up * b;
    // Scale elevated vertical component gently by swerveFactor for controllable snooker swerve
    const double effSinTheta = std::sin(theta) * (1.0 + s.swerveFactor);
    const Vec3 strikeDir = aimDir * std::cos(theta) - up * effSinTheta;

    cue.angVel = contact.cross(strikeDir * impulse) / I;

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
    }
    return true;
}

bool PhysicsSolver::step(TableState& state, double dt, ShotTelemetry* telemetry,
                         int touchingBallId) const {
    if (dt <= 0.0) return !isAtRest(state);

    Vec3 touchingInitPos{};
    if (touchingBallId >= 0 && touchingBallId < kMaxBalls) {
        touchingInitPos = state.balls[touchingBallId].pos;
    }

    // Clamp max frame dt to avoid spiral of death on frame hiccups
    double remaining = std::min(dt, 0.05);
    while (remaining > 1e-9) {
        double h = std::min(remaining, kSubstepDt);
        substep(state, h, telemetry, touchingBallId, touchingInitPos);
        remaining -= h;
    }
    return !isAtRest(state);
}

ShotTelemetry PhysicsSolver::simulateShotToRest(TableState& state, const ShotInput& shot,
                                                int touchingBallId, double maxSimSeconds) const {
    ShotTelemetry telemetry{};
    double startTime = state.simTime;

    Vec3 touchingInitPos{};
    if (touchingBallId >= 0 && touchingBallId < kMaxBalls) {
        touchingInitPos = state.balls[touchingBallId].pos;
    }

    applyCueStrike(state, shot, &telemetry.events);

    const int maxSteps = static_cast<int>(maxSimSeconds / kSubstepDt);
    for (int i = 0; i < maxSteps; ++i) {
        substep(state, kSubstepDt, &telemetry, touchingBallId, touchingInitPos);
        if (i > 10 && isAtRest(state)) {
            break;
        }
    }

    telemetry.duration = state.simTime - startTime;
    return telemetry;
}

void PhysicsSolver::substep(TableState& state, double dt, ShotTelemetry* telemetry,
                            int touchingBallId, const Vec3& touchingInitPos) const {
    state.simTime += dt;

    // 1. Integrate positions, orientations, and cloth sliding/rolling friction
    for (auto& b : state.balls) {
        if (!b.inTable || b.pocketed) continue;
        integrateBallCloth(b, dt);
    }

    // 2. Iterative ball-ball impulse resolution (handles dense 15-red break clusters cleanly)
    for (int iter = 0; iter < 4; ++iter) {
        resolveBallBallCollisions(state, telemetry);
    }

    // 3. Straight cushions & curved WPBSA pocket knuckles
    resolveWallAndJawCollisions(state, telemetry);

    // 4. Pocket drops & drop animation
    checkPockets(state, dt, telemetry);

    // 5. Track touching-ball movement (WPBSA touching ball rule)
    if (telemetry && touchingBallId >= 0 && touchingBallId < kMaxBalls) {
        const auto& tb = state.balls[touchingBallId];
        Vec3 delta = tb.pos - touchingInitPos;
        if (delta.lengthSq() > 0.0004 * 0.0004 || tb.vel.lengthSq() > 0.005 * 0.005) {
            telemetry->touchingBallMoved = true;
        }
    }
}

void PhysicsSolver::integrateBallCloth(BallState& ball, double dt) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double g = s.gravity;

    // Advance position & visual quaternion
    ball.pos.x += ball.vel.x * dt;
    ball.pos.z += ball.vel.z * dt;
    ball.pos.y = R;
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

    // Vertical spin (side / english) decay on cloth
    if (std::abs(ball.angVel.y) > 1e-6) {
        const double spinDecel = (2.5 * s.muSpin * g / R) * dt;
        if (std::abs(ball.angVel.y) <= spinDecel) {
            ball.angVel.y = 0.0;
        } else {
            ball.angVel.y -= std::copysign(spinDecel, ball.angVel.y);
        }
    }

    // Snap negligible creep to full rest
    if (ball.vel.lengthSq() < kRestLinearSpeed * kRestLinearSpeed &&
        ball.angVel.lengthSq() < kRestAngularSpeed * kRestAngularSpeed) {
        ball.vel = {0.0, 0.0, 0.0};
        ball.angVel = {0.0, 0.0, 0.0};
    }
}

void PhysicsSolver::resolveBallBallCollisions(TableState& state, ShotTelemetry* telemetry) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double minDist = 2.0 * R;
    const double minDistSq = minDist * minDist;
    const double m = s.ballMass;
    const double I = s.ballInertia();

    for (int i = 0; i < kMaxBalls; ++i) {
        BallState& a = state.balls[i];
        if (!a.inTable || a.pocketed) continue;

        for (int j = i + 1; j < kMaxBalls; ++j) {
            BallState& b = state.balls[j];
            if (!b.inTable || b.pocketed) continue;

            const double dx = b.pos.x - a.pos.x;
            const double dz = b.pos.z - a.pos.z;
            const double distSq = dx * dx + dz * dz;
            if (distSq >= minDistSq) continue;

            const double dist = std::sqrt(distSq);
            Vec3 n{};
            if (dist > 1e-9) {
                n = {dx / dist, 0.0, dz / dist};
            } else {
                n = {1.0, 0.0, 0.0};
            }

            // Positional overlap separation
            const double overlap = minDist - dist;
            if (overlap > 0.0) {
                const double corr = 0.5 * overlap + 1e-7;
                a.pos.x -= n.x * corr;
                a.pos.z -= n.z * corr;
                b.pos.x += n.x * corr;
                b.pos.z += n.z * corr;
            }

            // Contact point relative velocity (A relative to B):
            // v_rel = (vA + wA x (R*n)) - (vB + wB x (-R*n))
            const Vec3 rA = n * R;
            const Vec3 rB = -n * R;
            const Vec3 vRel = (a.vel + a.angVel.cross(rA)) - (b.vel + b.angVel.cross(rB));
            const double vn = vRel.dot(n);

            if (vn <= 0.0) continue; // Separating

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
                const double jt = std::min(s.muBallBall * jn, (m / 7.0) * vtMag);
                const Vec3 jVec = tDir * jt;

                // Apply horizontal component to linear velocities (table slate absorbs vertical reaction)
                a.vel.x -= jVec.x / m;
                a.vel.z -= jVec.z / m;
                b.vel.x += jVec.x / m;
                b.vel.z += jVec.z / m;

                // Transfer spin torque (spin gearing)
                a.angVel += rA.cross(-jVec) / I;
                b.angVel += rB.cross(jVec) / I;
            }

            if (telemetry) {
                if (telemetry->firstHitBallId == -1) {
                    if (a.id == kCueBallId) telemetry->firstHitBallId = b.id;
                    else if (b.id == kCueBallId) telemetry->firstHitBallId = a.id;
                }
                if (jn > 0.002) {
                    Vec3 mid{(a.pos.x + b.pos.x) * 0.5, R, (a.pos.z + b.pos.z) * 0.5};
                    telemetry->events.push_back(ImpactEvent{
                        ImpactType::BallBall, state.simTime, a.id, b.id, jn, mid
                    });
                }
            }
        }
    }
}

void PhysicsSolver::applyCushionImpulse(BallState& ball, const Vec2& normal, double /*dt*/,
                                        ImpactType impactType, int pocketIdx,
                                        double simTime, ShotTelemetry* telemetry) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;
    const double m = s.ballMass;
    const double I = s.ballInertia();

    const Vec3 n{normal.x, 0.0, normal.z};
    const Vec3 t{-normal.z, 0.0, normal.x}; // Tangent along cushion face

    // Closing speed into cushion (> 0 when moving toward rail)
    const double vn = -(ball.vel.x * n.x + ball.vel.z * n.z);
    if (vn <= 0.0) return;

    // Contact point on cushion nose: -R * n horizontally
    const Vec3 rWall = -n * R;
    const Vec3 surfVel = ball.vel + ball.angVel.cross(rWall);
    const double vt = surfVel.dot(t);

    // Normal restitution impulse (slightly softer at high impact speeds as rubber compresses)
    const double speedFactor = std::clamp(1.0 - 0.025 * vn, 0.85, 1.0);
    const double eEff = s.eCushion * speedFactor;
    const double jn = m * (1.0 + eEff) * vn;

    // Tangential friction impulse (running/check side off cushion)
    const double jtMag = std::min(s.muCushion * jn, (2.0 / 7.0) * m * std::abs(vt));
    const double jt = std::copysign(jtMag, vt);

    ball.vel.x += (jn / m) * n.x - (jt / m) * t.x;
    ball.vel.z += (jn / m) * n.z - (jt / m) * t.z;

    // Cushion friction also modifies spin (and slightly damps top/backspin into cushion)
    const Vec3 fTang = t * (-jt);
    ball.angVel += rWall.cross(fTang) / I;
    ball.angVel.x *= 0.88;
    ball.angVel.z *= 0.88;

    if (telemetry && jn > 0.002) {
        telemetry->events.push_back(ImpactEvent{
            impactType, simTime, ball.id, pocketIdx, jn, ball.pos
        });
    }
}

void PhysicsSolver::resolveWallAndJawCollisions(TableState& state, ShotTelemetry* telemetry) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius;

    for (auto& b : state.balls) {
        if (!b.inTable || b.pocketed) continue;

        // 1. Check 6 straight rail segments
        for (const auto& rail : geom_.rails()) {
            const Vec2 ab = rail.b - rail.a;
            const double lenSq = ab.lengthSq();
            if (lenSq < 1e-12) continue;

            const Vec2 ap{b.pos.x - rail.a.x, b.pos.z - rail.a.z};
            const double proj = ap.dot(ab) / lenSq;

            // Only collide with the interior span of the rail segment; endpoints transition smoothly
            // into C1-tangent circular knuckles handled below.
            if (proj < 0.0 || proj > 1.0) continue;

            const double signedDist = ap.dot(rail.normal);
            if (signedDist < R && signedDist > -R) {
                const double pen = R - signedDist;
                b.pos.x += rail.normal.x * pen;
                b.pos.z += rail.normal.z * pen;
                applyCushionImpulse(b, rail.normal, kSubstepDt,
                                    ImpactType::BallCushion, -1, state.simTime, telemetry);
            }
        }

        // 2. Check 12 curved WPBSA pocket knuckles (circular arc jaws)
        for (const auto& k : geom_.knuckles()) {
            const double dx = b.pos.x - k.center.x;
            const double dz = b.pos.z - k.center.z;
            const double minDist = k.radius + R;
            const double distSq = dx * dx + dz * dz;
            if (distSq < minDist * minDist && distSq > 1e-12) {
                const double dist = std::sqrt(distSq);
                const Vec2 normal{dx / dist, dz / dist};
                const double pen = minDist - dist;
                b.pos.x += normal.x * pen;
                b.pos.z += normal.z * pen;
                applyCushionImpulse(b, normal, kSubstepDt,
                                    ImpactType::BallJaw, k.pocketIndex, state.simTime, telemetry);
            }
        }
    }
}

void PhysicsSolver::checkPockets(TableState& state, double dt, ShotTelemetry* telemetry) const {
    const TableSpec& s = geom_.spec();
    const double hw = s.halfWidth();
    const double hl = s.halfLength();

    for (auto& b : state.balls) {
        if (!b.inTable) continue;

        if (b.pocketed) {
            if (b.dropAnim < 1.0) {
                b.dropAnim = std::min(1.0, b.dropAnim + dt * 4.5);
                b.pos.y = s.ballRadius - 0.14 * (b.dropAnim * b.dropAnim);
                // Gently pull ball toward pocket drop center while falling
                if (b.pocketIndex >= 0 && b.pocketIndex < 6) {
                    const Vec2& dc = geom_.pockets()[b.pocketIndex].dropCenter;
                    b.pos.x += (dc.x - b.pos.x) * std::min(1.0, dt * 12.0);
                    b.pos.z += (dc.z - b.pos.z) * std::min(1.0, dt * 12.0);
                }
            }
            continue;
        }

        int capturedPocket = -1;
        for (const auto& p : geom_.pockets()) {
            const double dx = b.pos.x - p.dropCenter.x;
            const double dz = b.pos.z - p.dropCenter.z;
            if (dx * dx + dz * dz <= p.dropRadius * p.dropRadius) {
                capturedPocket = p.index;
                break;
            }
        }

        // Escape guard: if a fast ball passes beyond the cushion line inside a pocket throat,
        // capture it into the nearest pocket so it can never fly out the back of a pocket.
        if (capturedPocket == -1 &&
            (std::abs(b.pos.x) > hw + 0.032 || std::abs(b.pos.z) > hl + 0.032)) {
            double bestDistSq = std::numeric_limits<double>::max();
            for (const auto& p : geom_.pockets()) {
                double dx = b.pos.x - p.dropCenter.x;
                double dz = b.pos.z - p.dropCenter.z;
                double d2 = dx * dx + dz * dz;
                if (d2 < bestDistSq) {
                    bestDistSq = d2;
                    capturedPocket = p.index;
                }
            }
        }

        if (capturedPocket != -1) {
            b.pocketed = true;
            b.pocketIndex = capturedPocket;
            b.dropAnim = 0.01;
            const double entrySpeed = b.vel.length();
            b.vel = {0.0, 0.0, 0.0};
            b.angVel = {0.0, 0.0, 0.0};

            if (telemetry) {
                if (b.id == kCueBallId) {
                    telemetry->cueBallPocketed = true;
                } else {
                    telemetry->pocketedBallIds.push_back(b.id);
                }
                telemetry->events.push_back(ImpactEvent{
                    ImpactType::BallPocketed, state.simTime, b.id, capturedPocket,
                    entrySpeed * s.ballMass, b.pos
                });
            }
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
    const Vec2 dir{std::sin(aimYaw), -std::cos(aimYaw)};
    preview.cueStart = origin;

    double bestT = 10.0;
    int hitBallId = -1;

    // 1. Ray vs inflated spheres (radius = 2*R) for all active object balls
    const double twoR = 2.0 * R;
    const double twoRSq = twoR * twoR;
    for (const auto& b : state.balls) {
        if (!b.inTable || b.pocketed || b.id == kCueBallId) continue;
        Vec2 oc{origin.x - b.pos.x, origin.z - b.pos.z};
        double bTerm = oc.dot(dir);
        double cTerm = oc.lengthSq() - twoRSq;
        if (cTerm <= 0.0) continue; // Already touching
        if (bTerm >= 0.0) continue; // Behind aim direction
        double disc = bTerm * bTerm - cTerm;
        if (disc < 0.0) continue;
        double t = -bTerm - std::sqrt(disc);
        if (t > 1e-5 && t < bestT) {
            bestT = t;
            hitBallId = b.id;
        }
    }

    // 2. Ray vs straight rails (offset inward by R)
    double bestWallT = bestT;
    for (const auto& rail : geom_.rails()) {
        double denom = dir.dot(rail.normal);
        if (denom >= -1e-7) continue; // Moving away or parallel
        Vec2 aOff = rail.a + rail.normal * R;
        double t = (aOff - origin).dot(rail.normal) / denom;
        if (t > 1e-5 && t < bestWallT) {
            Vec2 hitP = origin + dir * t;
            Vec2 ab = rail.b - rail.a;
            double proj = (hitP - rail.a).dot(ab) / ab.lengthSq();
            if (proj >= 0.0 && proj <= 1.0) {
                bestWallT = t;
            }
        }
    }

    // 3. Ray vs curved knuckles (inflated by R)
    for (const auto& k : geom_.knuckles()) {
        double rad = k.radius + R;
        Vec2 oc = origin - k.center;
        double bTerm = oc.dot(dir);
        double cTerm = oc.lengthSq() - rad * rad;
        if (bTerm >= 0.0 || cTerm <= 0.0) continue;
        double disc = bTerm * bTerm - cTerm;
        if (disc < 0.0) continue;
        double t = -bTerm - std::sqrt(disc);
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

} // namespace snooker
