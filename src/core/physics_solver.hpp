#pragma once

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
    explicit PhysicsSolver(const TableGeometry& geometry);

    const TableGeometry& geometry() const { return geom_; }

    // Applies an instantaneous cue-tip strike to the cue ball in `state`.
    // Automatically enforces minimum legal elevation clearance if ShotInput.elevationDeg is below it.
    void applyCueStrike(TableState& state, const ShotInput& shot,
                        std::vector<ImpactEvent>* eventsOut = nullptr) const;

    // Advances the simulation by `dt` seconds using deterministic 1000 Hz internal substeps.
    // Returns true if any ball is still moving or animating a pocket drop.
    bool step(TableState& state, double dt, ShotTelemetry* telemetry = nullptr,
              int touchingBallId = -1) const;

    // Runs a complete shot headlessly until all balls come to rest (useful for tests & AI).
    ShotTelemetry simulateShotToRest(TableState& state, const ShotInput& shot,
                                     int touchingBallId = -1, double maxSimSeconds = 30.0) const;

    // Returns true if every active ball on the table is stationary and finished dropping.
    bool isAtRest(const TableState& state) const;

    // Computes analytical first-contact ghost-ball preview for aiming assistance overlays.
    AimPreview computeAimPreview(const TableState& state, double aimYaw) const;

    static constexpr double kSubstepDt = 1.0 / 1000.0; // 1000 Hz deterministic fixed substep

private:
    const TableGeometry& geom_;

    void substep(TableState& state, double dt, ShotTelemetry* telemetry,
                 int touchingBallId, const Vec3& touchingInitPos) const;
    void integrateBallCloth(BallState& ball, double dt) const;
    void resolveBallBallCollisions(TableState& state, ShotTelemetry* telemetry) const;
    void resolveWallAndJawCollisions(TableState& state, ShotTelemetry* telemetry) const;
    void checkPockets(TableState& state, double dt, ShotTelemetry* telemetry) const;
    void applyCushionImpulse(BallState& ball, const Vec2& normal, double dt,
                             ImpactType impactType, int pocketIdx,
                             double simTime, ShotTelemetry* telemetry) const;
};

} // namespace snooker
