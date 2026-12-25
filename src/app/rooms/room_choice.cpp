#include "app/rooms/room_choice.hpp"

#include "app/text/strings.hpp"

#include <algorithm>

namespace snooker::rooms {

std::string_view wordOf(Place place) {
    constexpr std::array<std::string_view, kPlaces> kWords{"quick", "ranked", "online", "career", "story", "practice", "training"};
    return kWords[static_cast<std::size_t>(place)];
}

const char* nameOf(Room room) {
    static constexpr text::Key kNames[kRooms] = {"room|Plain", "room|Club", "room|Arena", "room|Loft", "room|Studio"};
    return text::tr(kNames[static_cast<std::size_t>(room)]);
}

const char* nameOf(Place place) {
    static constexpr text::Key kNames[kPlaces] = {"Matches on this PC", "Ranked matches", "Matches with a friend online", "Career matches",
                                                  "Matches in the stories", "Practice table", "Lessons and drills"};
    return text::tr(kNames[static_cast<std::size_t>(place)]);
}

Room suggested(Place place, int stage) {
    switch (place) {
        case Place::Ranked: return Room::Arena;
        case Place::Career: return stage <= 0 ? Room::Club : stage == 1 ? Room::Loft : Room::Arena; // Up from the back room to the big hall
        case Place::Practice: return Room::Loft;
        case Place::Training: return Room::Studio; // Bright, with nothing to look at but the balls
        case Place::Quick: case Place::Online: case Place::Story: break;
    }
    return Room::Club;
}

Room roomFor(const Choices& mine, Place place, int stage) { return mine[static_cast<std::size_t>(place)].value_or(suggested(place, stage)); }

void pick(Choices& mine, Place place, Room room) { mine[static_cast<std::size_t>(place)] = room; }

void pickEverywhere(Choices& mine, Room room) { mine.fill(room); }

bool everywhere(const Choices& mine, Room room) {
    return std::all_of(mine.begin(), mine.end(), [room](const std::optional<Room>& r) { return r == room; });
}

} // namespace snooker::rooms
