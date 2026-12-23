#pragma once

#include "core/cue_room.hpp"
#include "core/table_geometry.hpp"
#include "core/types.hpp"

#include <optional>
#include <vector>

namespace snooker {

struct AimPreview {
    bool hitBall = false;
    bool hitCushion = false;
    int hitBallId = -1;
    Vec2 cueStart{};
    Vec2 ghostCenter{};       // Cue ball center at first impact
    Vec2 objectTargetDir{};   // Predicted initial object ball travel direction (unit XZ)
    Vec2 cueTangentDir{};     // Predicted cue ball 90-degree tangent line (unit XZ)
    double distance = 0.0;
};

class PhysicsSolver {
public:
    static constexpr double kFixedDt = 1.0 / 240.0;   // 240 Hz deterministic fixed timestep
    static constexpr double kSubstepDt = kFixedDt;    // Legacy alias
    static constexpr double kRestLinearSpeed = 0.003; // m/s (aligned with pure-roll angular threshold)
    static constexpr double kRestAngularSpeed = 0.12; // rad/s

    explicit PhysicsSolver(const TableGeometry& geometry);

    const TableGeometry& geometry() const { return geom_; }

    // The shot as what stands behind the cue ball lets it be played. Playing either is the same.
    CueRoom::Held held(const TableState& state, const ShotInput& shot) const;
    // Does the tip slip?
    bool slips(const TableState& state, const ShotInput& shot) const;

    // Applies an instantaneous cue-tip strike to the cue ball in `state`, as held() has it.
    void applyCueStrike(TableState& state, const ShotInput& shot,
                        std::vector<ImpactEvent>* eventsOut = nullptr) const;

    // Advances the simulation by one exact `kFixedDt` (1/240s) step using event-driven swept TOI CCD,
    // interleaved overlap projection, smooth gravitational pocket drops, and NaN/rest sanitization.
    void stepFixed(TableState& state, ShotTelemetry& telemetry,
                   int touchingBallId = -1, Vec2 touchingInitPos = {}) const;

    // Pointer overload of `stepFixed` returning true while any ball is moving or dropping.
    bool stepFixed(TableState& state, ShotTelemetry* telemetry,
                   int touchingBallId = -1, Vec2 touchingInitPos = {}) const;

    // Advances the simulation by `dt` seconds in deterministic fixed `kFixedDt` chunks.
    // Returns true if any ball is still moving or animating a pocket drop.
    bool step(TableState& state, double dt, ShotTelemetry* telemetry = nullptr,
              int touchingBallId = -1) const;
    bool step(TableState& state, double dt, ShotTelemetry& telemetry,
              int touchingBallId = -1) const;

    // Runs a complete shot headlessly until all balls come to rest (or maxSimSeconds elapses).
    ShotTelemetry simulateShotToRest(TableState& state, const ShotInput& shot,
                                     int touchingBallId = -1, double maxSimSeconds = 35.0) const;

    // Returns true if every active ball on the table is stationary and finished dropping.
    bool isAtRest(const TableState& state) const;

    // Computes analytical first-contact ghost-ball preview for aiming assistance overlays.
    AimPreview computeAimPreview(const TableState& state, double aimYaw) const;

    // Shot-aware preview: starts from the geometric preview, then strikes a copy of the table with
    // `shot` and runs the cue ball and the first ball it would hit up to their contact. The ghost
    // ball, the object ball's line and the cue ball's line then include squirt, swerve and throw
    // for the spin and speed actually set. Falls back to the geometric preview if the simulated
    // cue ball misses that ball, banks off a cushion first or stops short. Other balls are left
    // out of the run, so a ball that squirt or swerve would clip first is not shown.
    // No heap allocation; deterministic.
    AimPreview computeAimPreview(const TableState& state, const ShotInput& shot) const;

    // Interpolates render state between consecutive fixed-step snapshots (linear pos/dropAnim + Quat::slerp).
    static TableState interpolate(const TableState& prev, const TableState& curr, double alpha);

private:
    const TableGeometry& geom_;

    void stepInterval(TableState& state, double dt, ShotTelemetry* telemetry,
                      int touchingBallId, Vec2 touchingInitPos) const;
    void advanceAllActiveBalls(TableState& state, double dt) const;
    void integrateBallCloth(BallState& ball, double dt) const;
    // A grounded ball over the rounded slate edge of a drop hole rolls down it toward the hole.
    void applyPocketEdgeSlope(BallState& ball, double dt) const;
    // Horizontal acceleration (m/s^2) the rounded edge gives a grounded ball there; 0 off the curve.
    double pocketEdgeAccel(const BallState& ball, Vec2* towardHole = nullptr) const;
    // True when the edge pulls harder than rolling resistance holds: the ball cannot rest there.
    bool slidesOffPocketEdge(const BallState& ball) const;
    bool resolveBallBallImpulse(BallState& a, BallState& b, double simTime,
                                ShotTelemetry* telemetry) const;
    // A hit on balls that touch others: the whole group at once. Changes nothing when only these two
    // are involved.
    void resolveClusterImpact(TableState& state, int idxA, int idxB, double simTime,
                              ShotTelemetry* telemetry) const;
    // Stepped nose-contact impact (cushion rubber and pocket jaws). Returns the normal impulse.
    double resolveNoseImpact(BallState& ball, const Vec3& n, double h, double rh, double e) const;
    void applyCushionImpulse(BallState& ball, const Vec2& normal,
                             ImpactType impactType, int pocketIdx,
                             bool isBackLiner, double simTime,
                             ShotTelemetry* telemetry) const;
    void projectOverlaps(TableState& state, ShotTelemetry* telemetry) const;
    void captureBallInPocket(BallState& ball, int pocketIdx, double simTime,
                             ShotTelemetry* telemetry) const;
    void updatePocketsAndBounds(TableState& state, double dt, ShotTelemetry* telemetry) const;
    void sanitizeAndSleep(TableState& state) const;
};

} // namespace snooker
