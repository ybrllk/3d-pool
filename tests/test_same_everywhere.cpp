// The same shot must end the same way, to the last bit, on every PC and with every compiler: online
// play runs it on both sides. The numbers here were written down on one machine and hold on all.
#include <catch2/catch_test_macros.hpp>

#include "core/det_math.hpp"
#include "core/match_controller.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

using namespace snooker;

namespace {

double worst(double (*own)(double), double (*theirs)(double), double from, double to) {
    double most = 0.0;
    for (int i = 0; i <= 200000; ++i) {
        const double x = from + (to - from) * i / 200000.0;
        const double want = theirs(x);
        most = std::max(most, std::abs(own(x) - want) / std::max(std::abs(want), 1e-3));
    }
    return most;
}

struct Hash {
    uint64_t h = 14695981039346656037ULL;
    void add(uint64_t v) {
        for (int i = 0; i < 8; ++i) h = (h ^ ((v >> (8 * i)) & 0xFF)) * 1099511628211ULL;
    }
    void add(double v) { add(std::bit_cast<uint64_t>(v)); }
    void add(const TableState& t) {
        for (const auto& b : t.balls) {
            add(b.pos.x), add(b.pos.y), add(b.pos.z);
            add(b.orientation.w), add(b.orientation.x), add(b.orientation.y), add(b.orientation.z);
            add(static_cast<uint64_t>(b.pocketed));
        }
        add(t.simTime);
    }
};

// A few of everything the physics can do, from the break on, with whatever the shots bring
uint64_t played(GameRulesetType mode, TableSizeOption size) {
    MatchConfig c{};
    c.ruleset = mode;
    c.playMode = PlayMode::FreePractice;
    c.tableSize = size;
    MatchController mc;
    mc.startMatch(c);
    Hash h;
    int pots = 0, cushions = 0, contacts = 0;
    bool miscued = false, flew = false;
    const auto shoot = [&](const ShotInput& s) {
        REQUIRE(mc.executeShot(s));
        while (mc.phase() == TurnPhase::Simulating) {
            mc.update(1.0 / 60.0);
            flew = flew || mc.table().cueBall().pos.y > 1.2 * mc.geometry().spec().ballRadius;
        }
        const ShotTelemetry& t = mc.lastTelemetry();
        miscued = miscued || t.miscue;
        for (const ImpactEvent& e : t.events) {
            pots += e.type == ImpactType::BallPocketed;
            cushions += e.type == ImpactType::BallCushion;
            contacts += e.type == ImpactType::BallBall;
            h.add(static_cast<uint64_t>(e.type)), h.add(e.time), h.add(e.impulse);
        }
        const RulesState& r = mc.rulesState();
        h.add(static_cast<uint64_t>(r.phase)), h.add(static_cast<uint64_t>(r.lastFoul.cause.code));
        h.add(static_cast<uint64_t>(r.scores[0])), h.add(static_cast<uint64_t>(r.snooker.scores[0]));
        h.add(mc.table());
    };
    const double top = mc.geometry().spec().maxCueSpeed;
    const auto ready = [&] {
        if (mc.phase() != TurnPhase::Aiming) mc.placeCueBall(mc.geometry().findValidCueBallSpot(false, false, mc.table()));
        if (mc.phase() != TurnPhase::Aiming) mc.confirmCueBallPlacement();
    };
    const double yaw[] = {0.004, 0.9, -2.2, 3.0, -0.6, 1.7};
    const double speed[] = {1.0, 0.45, 0.7, 0.25, 0.8, 0.95};
    const double x[] = {0.0, 0.4, -0.3, 0.0, 0.2, -0.72}, y[] = {0.1, -0.3, 0.35, -0.5, 0.0, 0.2}; // The last one slips
    const double raise[] = {0.0, 0.0, 5.0, 0.0, 45.0, 0.0};                                       // The fifth one jumps
    for (int i = 0; i < 6; ++i) {
        ready();
        ShotInput s{};
        s.aimYaw = yaw[i];
        s.cueSpeed = speed[i] * top;
        s.tipOffsetX = x[i], s.tipOffsetY = y[i];
        s.elevationDeg = std::max(raise[i], mc.geometry().computeMinCueElevationDeg(mc.table(), yaw[i]));
        shoot(s);
    }
    // Into each corner pocket at the foot, one gently and one hard
    for (int i = 0; i < 2; ++i) {
        ready();
        const auto& pocket = *std::min_element(mc.geometry().pockets().begin(), mc.geometry().pockets().end(), [&](const auto& a, const auto& b) {
            const double way = i == 0 ? 1.0 : -1.0;
            return a.dropCenter.z + way * a.dropCenter.x < b.dropCenter.z + way * b.dropCenter.x;
        });
        const Vec2 hole{pocket.dropCenter.x, pocket.dropCenter.z}, way = Vec2{hole.x < 0.0 ? 1.0 : -1.0, 1.0}.normalized();
        int ball = -1;
        for (int id = 1; id < kMaxBalls && ball < 0; ++id)
            if (pool::isOnTable(mc.table().balls[static_cast<std::size_t>(id)]) && mc.moveBallInPractice(id, hole + way * 0.35)) ball = id;
        REQUIRE(ball > 0);
        bool set = false;
        for (double far = 0.75; !set && far < 1.2; far += 0.05) set = mc.moveBallInPractice(kCueBallId, hole + way * far);
        REQUIRE(set);
        ShotInput s{};
        s.aimYaw = dm::atan2(-way.x, way.z);
        s.cueSpeed = (i == 0 ? 0.2 : 0.8) * top;
        s.elevationDeg = mc.geometry().computeMinCueElevationDeg(mc.table(), s.aimYaw);
        shoot(s);
    }
    CHECK(pots > 0);
    CHECK(cushions > 0);
    CHECK(contacts > 0);
    CHECK(miscued);
    CHECK(flew);
    return h.h;
}

} // namespace

TEST_CASE("Own maths: as close as the system's", "[same]") {
    CHECK(worst(dm::sin, std::sin, -20.0, 20.0) < 1e-15);
    CHECK(worst(dm::cos, std::cos, -20.0, 20.0) < 1e-15);
    CHECK(worst(dm::sin, std::sin, -1e4, 1e4) < 1e-15);
    CHECK(worst(dm::tan, std::tan, -1.5, 1.5) < 2e-15);
    CHECK(worst(dm::asin, std::asin, -1.0, 1.0) < 1e-15);
    CHECK(worst(dm::acos, std::acos, -1.0, 1.0) < 1e-15);
    CHECK(worst(dm::exp, std::exp, -50.0, 50.0) < 1e-15);
    CHECK(worst(dm::log, std::log, 1e-6, 50.0) < 1e-15);
    for (int i = 0; i < 1000; ++i) {
        const double a = -3.14159 + i * 0.00628318;
        CHECK(std::abs(dm::atan2(2.5 * std::sin(a), 2.5 * std::cos(a)) - a) < 1e-15 * 4);
        const double x = 0.01 + i * 0.07;
        CHECK(std::abs(dm::pow(x, 0.4) / std::pow(x, 0.4) - 1.0) < 2e-15);
    }
}

TEST_CASE("Own maths: the edges", "[same]") {
    CHECK(dm::sin(0.0) == 0.0);
    CHECK(dm::cos(0.0) == 1.0);
    CHECK(dm::exp(0.0) == 1.0);
    CHECK(dm::log(1.0) == 0.0);
    CHECK(dm::pow(0.0, 0.4) == 0.0);
    CHECK(dm::pow(3.0, 0.0) == 1.0);
    CHECK(dm::exp(-1e9) == 0.0);
    CHECK(std::isinf(dm::exp(1e9)));
    CHECK(dm::atan2(0.0, 1.0) == 0.0);
    CHECK(dm::atan2(0.0, -1.0) == std::atan2(0.0, -1.0));
    CHECK(dm::atan2(-0.0, -1.0) == std::atan2(-0.0, -1.0));
    CHECK(dm::atan2(1.0, 0.0) == std::atan2(1.0, 0.0));
    CHECK(dm::atan2(-1.0, -1.0) == std::atan2(-1.0, -1.0));
    CHECK(dm::asin(1.0 + 1e-12) == dm::asin(1.0));
    CHECK(dm::acos(1.0) == 0.0);
    CHECK(std::isnan(dm::sin(std::numeric_limits<double>::infinity())));
    CHECK(std::isnan(dm::log(-1.0)));
    CHECK(std::isnan(dm::pow(-1.0, 0.5)));
}

// A change to the physics changes these, and that is fine: write the new ones down. What must never
// happen is one build passing and another failing.
TEST_CASE("Shots end the same on every PC and compiler", "[same][physics]") {
    CHECK(played(GameRulesetType::Heyball, TableSizeOption::JoyQ8_9ft) == 0x7be3525d09142b4eULL);
    CHECK(played(GameRulesetType::AmericanEightBall, TableSizeOption::JoyQ8_9ft) == 0x164c92695e1f3729ULL);
    CHECK(played(GameRulesetType::NineBall, TableSizeOption::JoyQ8_9ft) == 0xbc70c0ba25d87ddaULL);
    CHECK(played(GameRulesetType::ChineseNineBall, TableSizeOption::JoyQ8_9ft) == 0x11187234c31cf8c9ULL);
    CHECK(played(GameRulesetType::Snooker, TableSizeOption::JoyQ8_9ft) == 0x89752a6f140ce21bULL);
    CHECK(played(GameRulesetType::Snooker, TableSizeOption::WPBSA_12ft) == 0xe8327ffeec8c0b8bULL);
}
