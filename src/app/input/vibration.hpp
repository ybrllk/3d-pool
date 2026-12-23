#pragma once
// What the player's own shot feels like on a controller, and how it is said to the pad (no Raylib or
// Windows here; pad_motor.* sends it).

#include "app/input/gamepad.hpp"
#include "core/types.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace snooker::input {

// The two motors, 0..1: `low` is the heavy, slow one, `high` the light, quick one.
struct Motors {
    double low = 0.0, high = 0.0;
    bool on() const { return low > 0.0 || high > 0.0; }
    bool operator==(const Motors&) const = default;
};

struct Pulse {
    double low = 0.0, high = 0.0;
    double seconds = 0.0; // At full strength for half of it, then fading
};

// The tip on the cue ball: always light, a little more the harder the shot.
Pulse strikePulse(double impulse);
// The cue ball on the first ball. Only a break, or another shot as hard, is felt; nothing below kHardHit.
inline constexpr double kHardHit = 1.1; // N*s; a firm pot is about 0.6, a full break 2 or more
Pulse contactPulse(double impulse);

class Vibration {
public:
    void shotBegins() { contact_ = false; }
    void feel(const ImpactEvent& e); // The next event of the player's own shot
    void add(const Pulse& p);
    void stop();
    void update(double dt);
    Motors now() const;

private:
    struct Running {
        Pulse pulse{};
        double age = 0.0;
        bool on = false;
    };
    std::array<Running, 4> running_{};
    bool contact_ = false; // The first ball has been hit
};

// The message that sets a PlayStation pad's motors over its cable, `length` bytes as the pad asks for.
// It says "motors only", so the lights stay as they are. Empty for any other pad.
std::vector<uint8_t> cableReport(PadLink link, const Motors& m, std::size_t length);
// By cable the pad sends 64 bytes at a time. Over Bluetooth it is left alone: the first message there
// changes how it reports its buttons until it is switched off, and the game could no longer read them.
bool byCable(std::size_t inputReportLength);

// Which of up to four Xbox-type pads is the one in use: Windows numbers them its own way, so they are told
// apart by what is held on them. -1: none is there.
int samePad(const PadRaw& used, const std::array<std::optional<PadRaw>, kMaxPads>& pads);

} // namespace snooker::input
