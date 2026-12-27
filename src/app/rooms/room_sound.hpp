#pragma once

// What the room sounds like from moment to moment: who is there, when they fall silent, what they
// clap for and where music plays. Pure; the audio engine plays it.

#include "app/audio/mixer.hpp"
#include "app/rooms/room_looks.hpp"
#include "core/table_geometry.hpp"

#include <optional>

namespace snooker::rooms {

struct Now {
    Room room = Room::Plain;
    bool atTable = false;   // Off it: the menus
    bool match = false;     // A match that is watched, not practice or training
    bool hush = false;      // Somebody is about to play, or the balls are rolling
    bool walkOn = false;    // The players are coming in
};

// The room's sounds as they come and go: silence falls quickly and talk comes back slowly.
class RoomSound {
public:
    void update(double dt, const Now& now);
    // How loud each is. The two volumes are the player's, 0..1.
    audio::RoomLevels levels(double people, double music) const;

private:
    double air_ = 0.0, club_ = 0.0, hall_ = 0.0, music_ = 0.0, walkOn_ = 0.0;
    double sinceWalkOn_ = 1e9;
};

enum class Event : uint8_t { WalkOn, FineShot, Fifty, Hundred, Maximum, Rack, FineRack, Match };
// Nothing where nobody would.
std::optional<audio::Clapping> clapsFor(Room room, Event event);

// A pot worth clapping: over a long way for the size of the table, or off a cushion. `before` is the
// table as it stood; whether the shot was fair is for the rules to say.
bool fineShot(const TableState& before, const ShotTelemetry& shot, const TableGeometry& geometry);

} // namespace snooker::rooms
