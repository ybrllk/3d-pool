#include "app/rooms/room_looks.hpp"

namespace snooker::rooms {

namespace {

constexpr std::array<std::string_view, kRooms> kWords{"plain", "club", "arena", "loft", "studio"};

Light club() { // Warm: three shades, brass picture lamps, the bar at the far end
    Light l;
    l.lamp = Lamp::Shades;
    l.radiance = {4.9f, 4.45f, 3.85f};
    l.above = {0.150f, 0.112f, 0.078f};
    l.below = {0.085f, 0.055f, 0.034f};
    l.fill = {1.05f, 0.82f, 0.58f};
    l.around = 0.72f; // The table stands out
    l.mirrors = true;
    const Xyz warm{6.4f, 3.9f, 1.9f};
    l.glows = {{{{-1.9f, 2.0f, -8.0f}, 0.7f, {4.6f, 2.5f, 0.95f}}, {{1.9f, 2.0f, -8.0f}, 0.7f, {4.6f, 2.5f, 0.95f}},
                {{-7.1f, 2.35f, -3.9f}, 0.14f, warm}, {{-7.1f, 2.35f, 3.9f}, 0.14f, warm},
                {{7.1f, 2.35f, -3.9f}, 0.14f, warm}, {{7.1f, 2.35f, 3.9f}, 0.14f, warm},
                {{0.0f, 0.55f, 8.4f}, 0.5f, {5.0f, 1.9f, 0.45f}}}};
    l.count = 7;
    return l;
}

Light arena() { // A final on television: dark and still, soft white light on the table alone
    Light l;
    l.lamp = Lamp::Ring;
    l.radiance = {4.8f, 4.75f, 4.65f};
    l.above = {0.058f, 0.058f, 0.061f};
    l.below = {0.017f, 0.017f, 0.018f};
    l.fill = {0.46f, 0.46f, 0.47f};
    l.mirrors = true;
    const Xyz screen{0.34f, 0.37f, 0.42f}, wall{0.42f, 0.41f, 0.39f}; // The screens at the ends, the lit wall behind the people
    l.glows = {{{{-1.7f, 2.5f, -8.4f}, 0.9f, screen}, {{1.7f, 2.5f, -8.4f}, 0.9f, screen}, {{-1.7f, 2.5f, 8.4f}, 0.9f, screen}, {{1.7f, 2.5f, 8.4f}, 0.9f, screen},
                {{-7.3f, 3.2f, -3.0f}, 1.2f, wall}, {{7.3f, 3.2f, -3.0f}, 1.2f, wall}, {{-7.3f, 3.2f, 3.0f}, 1.2f, wall}, {{7.3f, 3.2f, 3.0f}, 1.2f, wall}}};
    l.count = 8;
    return l;
}

Light loft() { // Neon on brick, the city behind the glass
    Light l;
    l.lamp = Lamp::Tubes;
    l.radiance = {4.8f, 4.5f, 4.6f};
    l.above = {0.085f, 0.062f, 0.125f};
    l.below = {0.050f, 0.030f, 0.075f};
    l.fill = {0.62f, 0.50f, 0.78f};
    l.mirrors = true;
    const Xyz pink{13.0f, 1.4f, 6.4f}, cyan{0.9f, 8.6f, 12.0f};
    l.glows = {{{{-7.2f, 2.3f, -3.4f}, 0.5f, pink}, {{7.2f, 2.3f, -3.4f}, 0.5f, cyan}, {{-7.2f, 2.3f, 3.6f}, 0.5f, cyan}, {{7.2f, 2.3f, 3.6f}, 0.5f, pink},
                {{0.0f, 2.4f, -8.7f}, 1.6f, {1.5f, 1.2f, 3.2f}}, {{0.0f, 2.3f, 8.7f}, 0.7f, {7.0f, 1.2f, 4.2f}}}};
    l.count = 6;
    return l;
}

Light studio() { // Bright and flat, the colours of the menus
    Light l;
    l.radiance = {4.6f, 4.55f, 4.45f};
    l.above = {0.46f, 0.46f, 0.47f};
    l.below = {0.36f, 0.35f, 0.34f};
    l.fill = {0.85f, 0.85f, 0.85f};
    l.mirrors = true;
    l.glows[0] = {{0.0f, 4.3f, 0.0f}, 2.4f, {9.0f, 9.0f, 9.0f}};
    l.count = 1;
    return l;
}

} // namespace

std::string_view wordOf(Room room) { return kWords[static_cast<std::size_t>(room)]; }

std::optional<Room> roomNamed(std::string_view word) {
    for (int i = 0; i < kRooms; ++i)
        if (kWords[static_cast<std::size_t>(i)] == word) return static_cast<Room>(i);
    return std::nullopt;
}

const Light& lightOf(Room room) {
    static const std::array<Light, kRooms> kAll{Light{}, club(), arena(), loft(), studio()};
    return kAll[static_cast<std::size_t>(room)];
}

input::RoomBounds cameraRoom(Room room) {
    input::RoomBounds b;
    if (room == Room::Arena) b.halfX = 4.55, b.halfZ = 7.05; // tools/room-model/export.py leaves out what cannot be seen from there
    return b;
}

} // namespace snooker::rooms
