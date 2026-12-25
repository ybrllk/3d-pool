#pragma once

// The pictures of the rooms, painted on other threads while the player is in the menus, so that no match has to wait for
// its walls. Each is painted once and kept. Raylib-free and unit-tested.

#include "app/rooms/room_art.hpp"

#include <array>
#include <future>
#include <optional>
#include <vector>

namespace snooker::rooms {

// Its sides made powers of two, up unless the next one down is near. A graphics driver may need a program of its own for
// every other shape, and builds it in the middle of a match. `around`: the edges meet, for a picture that repeats.
Picture evened(const Picture& p, bool around);
// For Low quality: made from the picture there is, so that a change of quality waits for no painter.
Picture half(const Picture& p);

class Pictures {
public:
    void later(Room room); // When there is time
    void poll();           // Every frame: one picture at a time
    void now(Room room);   // All that are missing, at once
    const Picture& get(Art art); // Waits for it
    bool ready(Room room) const;

private:
    struct Sheet {
        std::future<Picture> coming;
        std::optional<Picture> done;
    };
    std::array<Sheet, kArts> all_;
    std::vector<Art> waiting_;

    Sheet& at(Art art) { return all_[static_cast<std::size_t>(art)]; }
    void start(Art art);
};

} // namespace snooker::rooms
