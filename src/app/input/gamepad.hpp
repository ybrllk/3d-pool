#pragma once
// What a controller means to the game (Raylib-free, unit-tested). pad_reader.* fills a PadRaw per
// controller; GamepadInput picks the one in use and turns it into sticks without drift, triggers
// that also work when they are only switches, and buttons with their press and repeat edges.

#include <array>
#include <cstdint>
#include <string_view>

namespace snooker::input {

// By position, named as on an Xbox pad: A is the lowest of the four, whatever is printed on it.
enum class PadButton : uint8_t { A, B, X, Y, L1, R1, View, Menu, LeftStick, RightStick, Up, Down, Left, Right, Count };
inline constexpr std::size_t kPadButtons = static_cast<std::size_t>(PadButton::Count);

// Whose symbols to show.
enum class PadStyle : uint8_t { Xbox, PlayStation, Nintendo };
PadStyle padStyleOf(std::string_view name);

// How a pad can be made to vibrate, from the id the system gives it.
enum class PadLink : uint8_t { None, Xbox, DualShock4, DualSense };
inline constexpr uint16_t kSonyVendor = 0x054C;
struct PadId {
    PadLink link = PadLink::None;
    uint16_t product = 0;
};
PadId padIdOf(std::string_view guid);

struct PadRaw {
    bool connected = false;
    PadStyle style = PadStyle::Xbox;
    PadLink link = PadLink::None;
    uint16_t product = 0;
    float leftX = 0.0f, leftY = 0.0f;   // -1..1, + is right / down, as the hardware reports it
    float rightX = 0.0f, rightY = 0.0f;
    float l2 = 0.0f, r2 = 0.0f;         // 0..1
    std::array<bool, kPadButtons> buttons{};

    bool down(PadButton b) const { return buttons[static_cast<std::size_t>(b)]; }
    void set(PadButton b, bool on) { buttons[static_cast<std::size_t>(b)] = on; }
};

inline constexpr int kMaxPads = 4;
using PadRaws = std::array<PadRaw, kMaxPads>;

struct Stick {
    double x = 0.0, y = 0.0; // + is right / up
    double length() const;
};
// Removes the rest position's wobble (in any direction) and stretches what is left to 0..1.
Stick deadZone(float x, float y);
// Slow near the centre, full speed at the edge.
double stickCurve(double v);

// A trigger that may be a plain switch. One that has ever stood halfway is taken as it is; until
// then a full press is drawn out over kRamp seconds, so there is still a power to choose.
class TriggerRamp {
public:
    static constexpr double kRamp = 1.6;
    double update(double raw, double dt);
    bool isSwitch() const { return !analog_; }

private:
    bool analog_ = false;
    double value_ = 0.0;
};

struct PadFrame {
    bool connected = false;     // The pad in use is there
    bool active = false;        // Something on it was touched this frame
    bool unplugged = false;     // The pad in use has just gone
    PadStyle style = PadStyle::Xbox;
    Stick left, right;
    double pull = 0.0;          // L2, 0..1
    double push = 0.0;          // R2, 0..1
    bool pushIsSwitch = true;   // R2 has no speed to measure
    std::array<bool, kPadButtons> down{}, pressed{};
    PadRaw raw{};               // As it was read
    // Menus: the D-pad or the left stick as four keys
    bool menuUp = false, menuDown = false, menuLeft = false, menuRight = false;

    bool isDown(PadButton b) const { return down[static_cast<std::size_t>(b)]; }
    bool wasPressed(PadButton b) const { return pressed[static_cast<std::size_t>(b)]; }
};

class GamepadInput {
public:
    static constexpr float kDead = 0.16f;       // Share of a stick's travel that is rest
    static constexpr double kMenuStick = 0.55;  // The stick counts as a direction key past this
    static constexpr double kMenuKeep = 0.35;   // ... until it comes back to here

    const PadFrame& update(const PadRaws& raws, double dt);
    const PadFrame& frame() const { return f_; }

private:
    bool touched(int pad, const PadRaw& now) const;

    PadFrame f_{};
    PadRaws prev_{};
    int current_ = -1;
    std::array<TriggerRamp, kMaxPads> pull_{};
    std::array<TriggerRamp, kMaxPads> push_{};
    // A pad without triggers, or one that has not reported them yet, reads as half pressed; a
    // trigger counts once it has been seen at rest.
    std::array<std::array<bool, 2>, kMaxPads> rested_{};
};

// Which device the hints speak about: the one last touched.
class DeviceTracker {
public:
    // `settling`: the pointer has just been locked or freed, which looks like a mouse move.
    void update(const PadFrame& pad, bool keyOrButton, double mouseTravel, bool settling);
    bool pad() const { return pad_; }

private:
    static constexpr double kMouseWake = 4.0; // Pixels in a frame: a nudged desk is not a move
    bool pad_ = false;
};

// The pad as menu keys. A button still held from the match when a panel opens does nothing there
// until it comes up, so the press that ended a shot cannot answer the question that follows.
struct PadMenuKeys {
    bool up = false, down = false, left = false, right = false;
    bool ok = false;                  // A
    bool back = false;                // B
    bool previous = false, next = false; // L1, R1
    bool x = false, y = false;
};
class PadMenuGate {
public:
    PadMenuKeys update(const PadFrame& f, bool menusOpen);

private:
    std::array<bool, 10> blocked_{};
};

// What B and Menu do. Each press has one owner, like Esc.
enum class PadBack : uint8_t { None, CloseControls, Resume, Pause, StopReplay, GoHome };
struct PadBackContext {
    bool playing = false, paused = false, controlsOpen = false, career = false, replay = false;
    bool editing = false; // A slider is being moved: B lets go of it
};
PadBack routePadBack(const PadBackContext& c, bool b, bool menu);

} // namespace snooker::input
