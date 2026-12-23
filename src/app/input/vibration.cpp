#include "app/input/vibration.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::input {

namespace {
double mix(double a, double b, double t) { return a + (b - a) * t; }
uint8_t toByte(double v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 0.0, 1.0) * 255.0)); }
} // namespace

Pulse strikePulse(double impulse) {
    constexpr double kFull = 2.3; // N*s, the hardest stroke in pool
    const double k = std::pow(std::clamp(impulse / kFull, 0.0, 1.0), 0.6);
    return {mix(0.0, 0.35, k), mix(0.25, 0.70, k), mix(0.05, 0.09, k)};
}

Pulse contactPulse(double impulse) {
    if (impulse < kHardHit) return {};
    constexpr double kFull = 2.2;
    const double k = std::clamp((impulse - kHardHit) / (kFull - kHardHit), 0.0, 1.0);
    return {mix(0.5, 1.0, k), mix(0.3, 0.7, k), mix(0.16, 0.30, k)};
}

void Vibration::feel(const ImpactEvent& e) {
    if (e.type == ImpactType::CueStrike) add(strikePulse(e.impulse));
    if (e.type == ImpactType::BallBall && !contact_ && (e.ballA == kCueBallId || e.ballB == kCueBallId)) {
        contact_ = true;
        add(contactPulse(e.impulse));
    }
}

void Vibration::add(const Pulse& p) {
    if (p.seconds <= 0.0) return;
    // In a free place, else in the place of the one nearest its end
    auto it = std::find_if(running_.begin(), running_.end(), [](const Running& r) { return !r.on; });
    if (it == running_.end())
        it = std::min_element(running_.begin(), running_.end(),
                              [](const Running& a, const Running& b) { return a.pulse.seconds - a.age < b.pulse.seconds - b.age; });
    *it = {p, 0.0, true};
}

void Vibration::stop() { running_ = {}; }

void Vibration::update(double dt) {
    for (Running& r : running_) {
        if (!r.on) continue;
        r.age += std::max(dt, 0.0);
        if (r.age >= r.pulse.seconds) r = {};
    }
}

Motors Vibration::now() const {
    Motors m{};
    for (const Running& r : running_) {
        if (!r.on) continue;
        const double left = std::clamp((r.pulse.seconds - r.age) / (0.5 * r.pulse.seconds), 0.0, 1.0);
        m.low = std::max(m.low, r.pulse.low * left);
        m.high = std::max(m.high, r.pulse.high * left);
    }
    return m;
}

std::vector<uint8_t> cableReport(PadLink link, const Motors& m, std::size_t length) {
    if (link != PadLink::DualShock4 && link != PadLink::DualSense) return {};
    const bool old = link == PadLink::DualShock4;
    std::vector<uint8_t> r(std::max<std::size_t>(length, old ? 32 : 48), 0);
    r[0] = old ? 0x05 : 0x02; // Which message this is
    r[1] = old ? 0x01 : 0x03; // What in it counts: the motors
    const std::size_t at = old ? 4 : 3;
    r[at] = toByte(m.high); // The light motor sits on the right
    r[at + 1] = toByte(m.low);
    return r;
}

bool byCable(std::size_t inputReportLength) { return inputReportLength == 64; }

int samePad(const PadRaw& used, const std::array<std::optional<PadRaw>, kMaxPads>& pads) {
    int best = -1;
    double bestOff = 0.0;
    for (int i = 0; i < kMaxPads; ++i) {
        const auto& p = pads[static_cast<std::size_t>(i)];
        if (!p) continue;
        double off = std::abs(p->leftX - used.leftX) + std::abs(p->leftY - used.leftY) + std::abs(p->rightX - used.rightX) +
                     std::abs(p->rightY - used.rightY) + std::abs(p->l2 - used.l2) + std::abs(p->r2 - used.r2);
        for (std::size_t b = 0; b < kPadButtons; ++b) off += p->buttons[b] != used.buttons[b] ? 1.0 : 0.0;
        if (best < 0 || off < bestOff) {
            best = i;
            bestOff = off;
        }
    }
    return best;
}

} // namespace snooker::input
