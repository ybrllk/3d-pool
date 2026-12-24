#include "app/input/gamepad.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace snooker::input {

PadStyle padStyleOf(std::string_view name) {
    std::string n(name);
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto has = [&](const char* s) { return n.find(s) != std::string::npos; };
    if (has("ps3") || has("ps4") || has("ps5") || has("playstation") || has("dualshock") || has("dualsense") || has("sony"))
        return PadStyle::PlayStation;
    if (has("nintendo") || has("switch")) return PadStyle::Nintendo;
    return PadStyle::Xbox;
}

double Stick::length() const { return std::hypot(x, y); }

Stick deadZone(float x, float y) {
    const double len = std::hypot(static_cast<double>(x), static_cast<double>(y));
    const double dead = static_cast<double>(GamepadInput::kDead);
    if (len <= dead) return {};
    const double out = std::min(1.0, (len - dead) / (0.97 - dead)); // Worn sticks stop short of the edge
    return {static_cast<double>(x) / len * out, -static_cast<double>(y) / len * out};
}

double stickCurve(double v) { return v * std::pow(std::abs(v), 1.4); }

double TriggerRamp::update(double raw, double dt) {
    raw = std::clamp(raw, 0.0, 1.0);
    if (raw > 0.08 && raw < 0.92) analog_ = true;
    if (analog_ || raw < 0.5) value_ = raw;
    else value_ = std::min(1.0, value_ + std::max(dt, 0.0) / kRamp);
    return value_;
}

bool GamepadInput::touched(int pad, const PadRaw& now) const {
    const PadRaw& was = prev_[static_cast<std::size_t>(pad)];
    for (std::size_t b = 0; b < kPadButtons; ++b)
        if (now.buttons[b] && !was.buttons[b]) return true;
    return now.l2 > 0.25f || now.r2 > 0.25f || deadZone(now.leftX, now.leftY).length() > 0.3 ||
           deadZone(now.rightX, now.rightY).length() > 0.3;
}

PadId padIdOf(std::string_view guid) {
    if (guid.starts_with("78696e707574")) return {PadLink::Xbox, 0}; // "xinput"
    if (guid.size() < 20 || !guid.starts_with("03")) return {};
    const auto number = [&](std::size_t at) { // Two bytes, the low one first
        unsigned v = 0;
        for (const std::size_t i : {at + 2, at + 3, at, at + 1}) {
            const char h = guid[i];
            const int digit = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : -1;
            if (digit < 0) return uint16_t{0};
            v = v * 16 + static_cast<unsigned>(digit);
        }
        return static_cast<uint16_t>(v);
    };
    if (number(8) != kSonyVendor) return {};
    const uint16_t product = number(16);
    switch (product) {
        case 0x05C4:
        case 0x09CC: return {PadLink::DualShock4, product};
        case 0x0CE6:
        case 0x0DF2: return {PadLink::DualSense, product};
        default: return {};
    }
}

const PadFrame& GamepadInput::update(const PadRaws& read, double dt) {
    PadFrame f{};
    PadRaws raws = read;
    for (std::size_t i = 0; i < raws.size(); ++i) {
        const auto settle = [&](float& v, bool& rested) {
            rested = raws[i].connected && (rested || v < 0.1f);
            if (!rested) v = 0.0f;
        };
        settle(raws[i].l2, rested_[i][0]);
        settle(raws[i].r2, rested_[i][1]);
    }
    f.unplugged = current_ >= 0 && !raws[static_cast<std::size_t>(current_)].connected;
    if (f.unplugged) current_ = -1;
    // The other player picks up their own pad, but never in the middle of this one's stroke
    const bool busy = current_ >= 0 && (f_.pull > 0.05 || f_.push > 0.05);
    for (int i = 0; i < kMaxPads && !busy; ++i) {
        const PadRaw& r = raws[static_cast<std::size_t>(i)];
        if (r.connected && i != current_ && touched(i, r) &&
            (current_ < 0 || !touched(current_, raws[static_cast<std::size_t>(current_)]))) {
            current_ = i;
            break;
        }
    }
    if (current_ >= 0) {
        const auto c = static_cast<std::size_t>(current_);
        const PadRaw& r = raws[c];
        f.connected = true;
        f.active = touched(current_, r);
        f.style = r.style;
        f.raw = r;
        f.left = deadZone(r.leftX, r.leftY);
        f.right = deadZone(r.rightX, r.rightY);
        f.pull = pull_[c].update(r.l2, dt);
        // R2 has nothing to choose by holding it, so a switch counts as pressed at once
        push_[c].update(r.r2, dt);
        f.push = std::clamp(static_cast<double>(r.r2), 0.0, 1.0);
        f.pushIsSwitch = push_[c].isSwitch();
        for (std::size_t b = 0; b < kPadButtons; ++b) {
            f.down[b] = r.buttons[b];
            f.pressed[b] = r.buttons[b] && !prev_[c].buttons[b];
        }
        const auto dir = [&](PadButton b, double v, bool was) { return r.down(b) || v > (was ? kMenuKeep : kMenuStick); };
        // Only the stick's main direction, so a sloppy push does not move twice
        const bool across = std::abs(f.left.x) > std::abs(f.left.y);
        f.menuUp = dir(PadButton::Up, across ? 0.0 : f.left.y, f_.menuUp);
        f.menuDown = dir(PadButton::Down, across ? 0.0 : -f.left.y, f_.menuDown);
        f.menuLeft = dir(PadButton::Left, across ? -f.left.x : 0.0, f_.menuLeft);
        f.menuRight = dir(PadButton::Right, across ? f.left.x : 0.0, f_.menuRight);
    }
    prev_ = raws;
    f_ = f;
    return f_;
}

void DeviceTracker::update(const PadFrame& pad, bool keyOrButton, double mouseTravel, bool settling) {
    if (pad.active) pad_ = true;
    else if (keyOrButton || (!settling && mouseTravel > kMouseWake) || pad.unplugged) pad_ = false;
}

PadMenuKeys PadMenuGate::update(const PadFrame& f, bool menusOpen) {
    std::array<bool, 10> k{f.menuUp, f.menuDown, f.menuLeft, f.menuRight, f.isDown(PadButton::A),
                          f.isDown(PadButton::B), f.isDown(PadButton::L1), f.isDown(PadButton::R1), f.isDown(PadButton::X), f.isDown(PadButton::Y)};
    for (std::size_t i = 0; i < k.size(); ++i) {
        blocked_[i] = k[i] && (blocked_[i] || !menusOpen);
        k[i] = k[i] && !blocked_[i];
    }
    return {k[0], k[1], k[2], k[3], k[4], k[5], k[6], k[7], k[8], k[9]};
}

PadBack routePadBack(const PadBackContext& c, bool b, bool menu) {
    if (b && c.editing) return PadBack::None;
    if (!b && !menu) return PadBack::None;
    if (c.controlsOpen) return PadBack::CloseControls;
    if (c.career) return b ? PadBack::GoHome : PadBack::None;
    if (!c.playing) return PadBack::None;
    if (c.paused) return PadBack::Resume;
    if (b) return c.replay ? PadBack::StopReplay : PadBack::None; // The stroke controller sees B too
    return PadBack::Pause;
}

} // namespace snooker::input
