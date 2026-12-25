#pragma once

// The pictures of the rooms, painted on other threads while the player is in the menus, so that no match has to wait for
// its walls. Each is painted once and kept. Raylib-free and unit-tested.

#include "app/rooms/room_art.hpp"

#include <array>
#include <future>
#include <optional>
#include <vector>

namespace snooker::rooms {

class Pictures {
public:
    void setHalf(bool half); // Half as wide: Low quality. Drops what was painted for the other
    void later(Room room);   // When there is time
    void poll();             // Every frame: one picture at a time
    void now(Room room);     // All that are missing, at once
    const Picture& get(Art art); // Waits for it
    bool ready(Room room) const;

private:
    struct Sheet {
        std::future<Picture> coming;
        std::optional<Picture> done;
    };
    std::array<Sheet, kArts> all_;
    std::vector<Art> waiting_;
    std::vector<std::future<Picture>> dropped_; // Still being painted
    bool half_ = false;

    Sheet& at(Art art) { return all_[static_cast<std::size_t>(art)]; }
    void start(Art art);
};

} // namespace snooker::rooms
