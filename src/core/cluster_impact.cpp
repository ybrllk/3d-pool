#include "core/physics_solver.hpp"

#include <algorithm>
#include <array>
#include <cmath>

// A hit on balls that touch, or nearly do. Two phenolic balls meeting at speed v squash by
// (5 m v^2 / 8 k)^(2/5), most of a millimetre on a hard break, and stay together for about 0.2 ms, so
// in a rack every ball is pushing on its neighbours at once. Taking the pairs one after another
// instead sends nearly everything to whichever ball the list reaches first.
//
// Here the group is integrated through the hit as elastic spheres (Hertz contact, with Tsuji's
// damping, which gives the same restitution at every speed). Only the velocities are kept: the hit
// is over in a millisecond or so, and leaving the balls where they were means it can never push
// one into a cushion. It uses the same friction law as a two-ball hit, no random numbers and no heap.

namespace snooker {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kYoung = 5.84e9;          // Pa, phenolic resin
constexpr double kPoisson = 0.34;
constexpr double kStep = 2.0e-6;           // s; a contact lasts about 100 steps. Halving it changes nothing
constexpr int kMaxSteps = 3000;
constexpr double kNextContact = 4.0e-4;    // s; a pair closing later than this is a separate hit
constexpr double kAirEps = 1e-7;

struct Pair {
    int a = 0, b = 0;      // Places in the group
    double impulse = 0.0;
    bool touched = false;
};
} // namespace

void PhysicsSolver::resolveClusterImpact(TableState& state, int idxA, int idxB, double simTime,
                                         ShotTelemetry* telemetry) const {
    const TableSpec& s = geom_.spec();
    const double R = s.ballRadius, twoR = 2.0 * R, m = s.ballMass, inertia = s.ballInertia();
    const auto usable = [&](const BallState& b) {
        return b.inTable && !b.pocketed && b.pos.y <= R + kAirEps && b.vel.y <= 0.0;
    };
    const BallState& first = state.balls[static_cast<std::size_t>(idxA)];
    const BallState& second = state.balls[static_cast<std::size_t>(idxB)];
    if (!usable(first) || !usable(second)) return;

    const double k = 4.0 / 3.0 * kYoung / (2.0 * (1.0 - kPoisson * kPoisson)) * std::sqrt(0.5 * R);
    const double dx0 = second.pos.x - first.pos.x, dz0 = second.pos.z - first.pos.z;
    const double d0 = std::sqrt(dx0 * dx0 + dz0 * dz0);
    if (d0 < 1e-9) return;
    const double closing = ((first.vel.x - second.vel.x) * dx0 + (first.vel.z - second.vel.z) * dz0) / d0;
    if (closing <= 1e-9) return;
    // A neighbour takes part if the squash reaches it
    const double reach = std::pow(0.625 * m * closing * closing / k, 0.4);

    // The group: everything linked to the pair by gaps smaller than that
    std::array<int, kMaxBalls> group{};
    std::array<bool, kMaxBalls> in{};
    int n = 0;
    const auto join = [&](int i) {
        in[static_cast<std::size_t>(i)] = true;
        group[static_cast<std::size_t>(n++)] = i;
    };
    join(idxA);
    join(idxB);
    const double linkSq = (twoR + reach) * (twoR + reach);
    for (int g = 0; g < n; ++g) {
        const BallState& a = state.balls[static_cast<std::size_t>(group[static_cast<std::size_t>(g)])];
        for (int j = 0; j < kMaxBalls; ++j) {
            const BallState& b = state.balls[static_cast<std::size_t>(j)];
            if (in[static_cast<std::size_t>(j)] || !usable(b)) continue;
            const double dx = b.pos.x - a.pos.x, dz = b.pos.z - a.pos.z;
            if (dx * dx + dz * dz < linkSq) join(j);
        }
    }
    if (n < 3) return; // Just the two: the closed-form hit is exact
    std::sort(group.begin(), group.begin() + n);

    struct Body {
        double x, z, vx, vz;
        Vec3 w;
    };
    std::array<Body, kMaxBalls> body{};
    for (int i = 0; i < n; ++i) {
        const BallState& b = state.balls[static_cast<std::size_t>(group[static_cast<std::size_t>(i)])];
        body[static_cast<std::size_t>(i)] = {b.pos.x, b.pos.z, b.vel.x, b.vel.z, b.angVel};
    }
    std::array<Pair, kMaxBalls * (kMaxBalls - 1) / 2> pairs{};
    int nPairs = 0;
    for (int i = 0; i < n; ++i)
        for (int j = i + 1; j < n; ++j) pairs[static_cast<std::size_t>(nPairs++)] = {i, j};

    const double lnE = std::log(s.eBallBall);
    const double damping = 2.0 * std::sqrt(5.0 / 6.0) * (-lnE / std::sqrt(kPi * kPi + lnE * lnE)) * std::sqrt(1.5 * k * 0.5 * m);

    for (int step = 0; step < kMaxSteps; ++step) {
        std::array<double, kMaxBalls> fx{}, fz{};
        bool contact = false;
        double next = 1.0; // s until the next pair meets
        for (int p = 0; p < nPairs; ++p) {
            Pair& pr = pairs[static_cast<std::size_t>(p)];
            const auto ia = static_cast<std::size_t>(pr.a), ib = static_cast<std::size_t>(pr.b);
            Body &a = body[ia], &b = body[ib];
            const double dx = b.x - a.x, dz = b.z - a.z, dSq = dx * dx + dz * dz;
            const double rate = (a.vx - b.vx) * dx + (a.vz - b.vz) * dz; // Closing speed times distance
            if (dSq >= twoR * twoR) {
                if (rate > 0.0 && dSq < 1.5 * twoR * twoR) {
                    const double d = std::sqrt(dSq);
                    next = std::min(next, (d - twoR) * d / rate);
                }
                continue;
            }
            contact = true;
            const double d = std::sqrt(dSq), nx = dx / d, nz = dz / d, squash = twoR - d;
            const double root = std::sqrt(squash);
            const double force = std::max(0.0, k * squash * root + damping * std::sqrt(root) * rate / d);
            fx[ia] -= force * nx;
            fz[ia] -= force * nz;
            fx[ib] += force * nx;
            fz[ib] += force * nz;
            pr.impulse += force * kStep;
            if (!pr.touched) {
                pr.touched = true;
                if (telemetry && telemetry->firstHitBallId == -1) {
                    const int ga = group[ia], gb = group[ib];
                    if (ga == kCueBallId) telemetry->firstHitBallId = gb;
                    else if (gb == kCueBallId) telemetry->firstHitBallId = ga;
                }
            }

            // Rubbing, as in a two-ball hit but a little at a time
            const Vec3 normal{nx, 0.0, nz};
            const Vec3 rA = normal * R;
            const Vec3 rel = Vec3{a.vx - b.vx, 0.0, a.vz - b.vz} + a.w.cross(rA) + b.w.cross(rA);
            const Vec3 slip = rel - normal * rel.dot(normal);
            const double slide = slip.length();
            if (slide > 1e-6) {
                const Vec3 j = slip * (std::min(s.muBallBall(slide) * force * kStep, (m / 7.0) * slide) / slide);
                a.vx -= j.x / m;
                a.vz -= j.z / m;
                b.vx += j.x / m;
                b.vz += j.z / m;
                a.w += rA.cross(-j) / inertia;
                b.w += (-rA).cross(j) / inertia;
            }
        }
        double dt = kStep;
        if (!contact) {
            if (next > kNextContact) break;
            dt = std::max(next, kStep); // Nothing touches: straight to the next meeting
        }
        for (int i = 0; i < n; ++i) {
            const auto u = static_cast<std::size_t>(i);
            Body& b = body[u];
            b.vx += fx[u] / m * kStep;
            b.vz += fz[u] / m * kStep;
            b.x += b.vx * dt;
            b.z += b.vz * dt;
        }
    }

    for (int i = 0; i < n; ++i) {
        const Body& from = body[static_cast<std::size_t>(i)];
        BallState& b = state.balls[static_cast<std::size_t>(group[static_cast<std::size_t>(i)])];
        b.vel.x = from.vx;
        b.vel.z = from.vz;
        b.angVel = from.w;
    }
    if (telemetry) {
        for (int p = 0; p < nPairs; ++p) {
            const Pair& pr = pairs[static_cast<std::size_t>(p)];
            if (pr.impulse <= 0.002) continue;
            const BallState& a = state.balls[static_cast<std::size_t>(group[static_cast<std::size_t>(pr.a)])];
            const BallState& b = state.balls[static_cast<std::size_t>(group[static_cast<std::size_t>(pr.b)])];
            telemetry->events.push_back(ImpactEvent{ImpactType::BallBall, simTime, a.id, b.id, pr.impulse,
                                                    {(a.pos.x + b.pos.x) * 0.5, R, (a.pos.z + b.pos.z) * 0.5}});
        }
    }
}

} // namespace snooker
