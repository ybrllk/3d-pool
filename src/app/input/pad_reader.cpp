#include "app/input/pad_reader.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h> // Part of raylib, whose own calls do not say whether a pad could be mapped

#include <algorithm>

namespace snooker::input {

PadRaws readPads(bool* unknown) {
    PadRaws out{};
    if (unknown) *unknown = false;
    for (int i = 0; i < kMaxPads; ++i) {
        const int id = GLFW_JOYSTICK_1 + i;
        if (glfwJoystickPresent(id) != GLFW_TRUE) continue;
        GLFWgamepadstate st{};
        if (glfwJoystickIsGamepad(id) != GLFW_TRUE || glfwGetGamepadState(id, &st) != GLFW_TRUE) {
            if (unknown) *unknown = true;
            continue;
        }
        PadRaw& r = out[static_cast<std::size_t>(i)];
        r.connected = true;
        const char* name = glfwGetGamepadName(id);
        r.style = padStyleOf(name ? name : "");
        const char* guid = glfwGetJoystickGUID(id);
        const PadId known = padIdOf(guid ? guid : "");
        r.link = known.link;
        r.product = known.product;
        r.leftX = st.axes[GLFW_GAMEPAD_AXIS_LEFT_X];
        r.leftY = st.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
        r.rightX = st.axes[GLFW_GAMEPAD_AXIS_RIGHT_X];
        r.rightY = st.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y];
        r.l2 = std::clamp((st.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] + 1.0f) * 0.5f, 0.0f, 1.0f);
        r.r2 = std::clamp((st.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] + 1.0f) * 0.5f, 0.0f, 1.0f);
        constexpr struct {
            PadButton to;
            int from;
        } kMap[] = {{PadButton::A, GLFW_GAMEPAD_BUTTON_A},
                    {PadButton::B, GLFW_GAMEPAD_BUTTON_B},
                    {PadButton::X, GLFW_GAMEPAD_BUTTON_X},
                    {PadButton::Y, GLFW_GAMEPAD_BUTTON_Y},
                    {PadButton::L1, GLFW_GAMEPAD_BUTTON_LEFT_BUMPER},
                    {PadButton::R1, GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER},
                    {PadButton::View, GLFW_GAMEPAD_BUTTON_BACK},
                    {PadButton::Menu, GLFW_GAMEPAD_BUTTON_START},
                    {PadButton::LeftStick, GLFW_GAMEPAD_BUTTON_LEFT_THUMB},
                    {PadButton::RightStick, GLFW_GAMEPAD_BUTTON_RIGHT_THUMB},
                    {PadButton::Up, GLFW_GAMEPAD_BUTTON_DPAD_UP},
                    {PadButton::Down, GLFW_GAMEPAD_BUTTON_DPAD_DOWN},
                    {PadButton::Left, GLFW_GAMEPAD_BUTTON_DPAD_LEFT},
                    {PadButton::Right, GLFW_GAMEPAD_BUTTON_DPAD_RIGHT}};
        for (const auto& m : kMap) r.set(m.to, st.buttons[m.from] == GLFW_PRESS);
    }
    return out;
}

} // namespace snooker::input
