// Vibration: what the player's own shot feels like on a controller, and what is sent to it.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/input/vibration.hpp"
#include "app/settings_io.hpp"

using namespace snooker;
using namespace snooker::input;
using Catch::Approx;

namespace {
ImpactEvent hit(ImpactType type, int a, int b, double impulse) {
    ImpactEvent e{};
    e.type = type;
    e.ballA = a;
    e.ballB = b;
    e.impulse = impulse;
    return e;
}
} // namespace

TEST_CASE("A stroke is a light tap, and a break is stronger", "[vibration]") {
    const Pulse soft = strikePulse(0.2), firm = strikePulse(0.7), hard = strikePulse(2.3);
    CHECK(soft.high > 0.2); // Still felt
    CHECK(firm.high > soft.high);
    CHECK(hard.high > firm.high);
    CHECK(hard.seconds < 0.1);
    CHECK(contactPulse(0.63).seconds == 0.0); // An ordinary pot
    const Pulse brk = contactPulse(2.0);
    CHECK(brk.low > hard.low);
    CHECK(brk.seconds > hard.seconds);
    CHECK(contactPulse(50.0).low <= 1.0);
    CHECK(strikePulse(50.0).high <= 1.0);
}

TEST_CASE("Only the cue ball's first ball is felt", "[vibration]") {
    Vibration v;
    v.shotBegins();
    v.feel(hit(ImpactType::BallBall, 3, 4, 2.0)); // Two other balls
    v.feel(hit(ImpactType::BallCushion, kCueBallId, -1, 2.0));
    CHECK_FALSE(v.now().on());
    v.feel(hit(ImpactType::BallBall, kCueBallId, 1, 2.0));
    CHECK(v.now().low > 0.5);
    v.update(1.0);
    CHECK_FALSE(v.now().on());
    v.feel(hit(ImpactType::BallBall, kCueBallId, 5, 2.0)); // Its second
    CHECK_FALSE(v.now().on());
    v.shotBegins();
    v.feel(hit(ImpactType::BallBall, 5, kCueBallId, 2.0)); // Named in either order
    CHECK(v.now().on());
}

TEST_CASE("Vibration fades, ends by itself and can be stopped", "[vibration]") {
    Vibration v;
    v.add({1.0, 0.5, 0.2});
    CHECK(v.now() == Motors{1.0, 0.5});
    v.update(0.15);
    CHECK(v.now().low == Approx(0.5));
    v.update(0.06);
    CHECK_FALSE(v.now().on());
    for (int i = 0; i < 10; ++i) v.add({1.0, 1.0, 0.2}); // More than there is room for
    CHECK(v.now() == Motors{1.0, 1.0});                  // Never beyond full
    v.stop();
    CHECK_FALSE(v.now().on());
}

TEST_CASE("A controller is known by the id the system gives it", "[vibration][pad]") {
    CHECK(padIdOf("78696e70757401000000000000000000").link == PadLink::Xbox);
    CHECK(padIdOf("030000004c050000c405000000000000").link == PadLink::DualShock4);
    CHECK(padIdOf("030000004c050000cc09000000000000").link == PadLink::DualShock4);
    CHECK(padIdOf("030000004c050000e60c000000000000").link == PadLink::DualSense);
    CHECK(padIdOf("030000004c050000f20d000000000000").product == 0x0DF2);
    CHECK(padIdOf("030000004c0500006802000000000000").link == PadLink::None); // An older one
    CHECK(padIdOf("030000007e0500000920000000000000").link == PadLink::None); // Another maker
    CHECK(padIdOf("").link == PadLink::None);
    CHECK(padIdOf("03000000zz").link == PadLink::None);
}

TEST_CASE("A cable message sets the motors and nothing else", "[vibration][pad]") {
    const Motors m{1.0, 0.5};
    const auto ds4 = cableReport(PadLink::DualShock4, m, 32);
    REQUIRE(ds4.size() == 32);
    CHECK(ds4[0] == 0x05);
    CHECK(ds4[1] == 0x01); // The lights are not in it
    CHECK(ds4[4] == 128);
    CHECK(ds4[5] == 255);
    const auto ds = cableReport(PadLink::DualSense, m, 63);
    REQUIRE(ds.size() == 63);
    CHECK(ds[0] == 0x02);
    CHECK(ds[1] == 0x03);
    CHECK(ds[2] == 0x00);
    CHECK(ds[3] == 128);
    CHECK(ds[4] == 255);
    CHECK(cableReport(PadLink::Xbox, m, 64).empty());
    CHECK(cableReport(PadLink::None, m, 64).empty());
    CHECK(byCable(64));
    CHECK_FALSE(byCable(78));  // Bluetooth
    CHECK_FALSE(byCable(547));
}

TEST_CASE("Of several controllers the one being held vibrates", "[vibration][pad]") {
    PadRaw used{};
    used.l2 = 0.8f;
    used.set(PadButton::A, true);
    std::array<std::optional<PadRaw>, kMaxPads> pads{};
    CHECK(samePad(used, pads) == -1);
    pads[1] = PadRaw{};
    CHECK(samePad(used, pads) == 1);
    pads[3] = used;
    CHECK(samePad(used, pads) == 3);
}

TEST_CASE("The pad in use keeps what was read from it", "[vibration][pad]") {
    PadRaws raws{};
    raws[2].connected = true;
    raws[2].link = PadLink::DualSense;
    raws[2].product = 0x0CE6;
    raws[2].set(PadButton::A, true);
    GamepadInput in;
    const PadFrame& f = in.update(raws, 1.0 / 60.0);
    CHECK(f.raw.link == PadLink::DualSense);
    CHECK(f.raw.product == 0x0CE6);
}

TEST_CASE("Vibration is on until it is switched off, and stays off", "[vibration][settings]") {
    app::AppSettings s{};
    CHECK(s.vibration);
    CHECK(app::parseSettings("[controls]\npad_aim_speed=1\n").vibration); // A file from before it
    s.vibration = false;
    CHECK_FALSE(app::parseSettings(app::serializeSettings(s)).vibration);
}
