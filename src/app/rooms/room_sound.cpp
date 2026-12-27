#include "app/rooms/room_sound.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::rooms {

namespace {

// How loud each is at its loudest, beside a firm hit of two balls at 1. The sounds themselves are all
// made to the same loudness.
constexpr double kAir = 0.035, kClub = 0.13, kHall = 0.17, kMusic = 0.38, kWalkOn = 0.55;

constexpr double kMusicAfterWalkOn = 3.0; // s, then it fades

void follow(double& value, double to, double dt, double rise, double fade) {
    value += (to - value) * (1.0 - std::exp(-dt / (to > value ? rise : fade)));
    if (std::abs(to - value) < 1e-4) value = to;
}

} // namespace

void RoomSound::update(double dt, const Now& now) {
    const bool arena = now.room == Room::Arena, club = now.room == Room::Club;
    sinceWalkOn_ = now.walkOn && now.atTable ? 0.0 : sinceWalkOn_ + dt;
    const bool walking = now.atTable && arena && now.match && sinceWalkOn_ < kMusicAfterWalkOn;
    follow(air_, now.atTable ? (club || arena ? 1.0 : 0.6) : 0.0, dt, 1.5, 0.8);
    // A club goes on talking, a little lower; a hall holds its breath
    follow(club_, now.atTable && club ? (now.hush ? 0.7 : 1.0) : 0.0, dt, 2.0, 0.6);
    follow(hall_, now.atTable && arena && now.match ? (now.hush ? 0.10 : 1.0) : 0.0, dt, 2.5, 0.7);
    // Music in the menus, and from a loudspeaker wherever nobody is watching a match
    follow(music_, !now.atTable ? 1.0 : arena ? 0.0 : club ? 0.45 : 0.65, dt, 1.2, 0.8);
    follow(walkOn_, walking ? 1.0 : 0.0, dt, 0.15, 1.0);
}

audio::RoomLevels RoomSound::levels(double people, double music) const {
    audio::RoomLevels l;
    l.air = static_cast<float>(kAir * air_ * people);
    l.club = static_cast<float>(kClub * club_ * people);
    l.hall = static_cast<float>(kHall * hall_ * people);
    l.music = static_cast<float>(kMusic * music_ * music);
    l.walkOn = static_cast<float>(kWalkOn * walkOn_ * music);
    return l;
}

std::optional<audio::Clapping> clapsFor(Room room, Event event) {
    using audio::Clapping;
    if (room == Room::Arena) {
        switch (event) {
            case Event::FineShot:
            case Event::Fifty: return Clapping::Polite;
            case Event::WalkOn:
            case Event::Hundred:
            case Event::Rack:
            case Event::FineRack: return Clapping::Warm;
            case Event::Maximum:
            case Event::Match: return Clapping::Long;
        }
    }
    if (room == Room::Club && (event == Event::Hundred || event == Event::Maximum || event == Event::FineRack || event == Event::Match)) return Clapping::Few;
    return std::nullopt;
}

bool fineShot(const TableState& before, const ShotTelemetry& shot, const TableGeometry& geometry) {
    const int id = shot.firstHitBallId;
    const auto drop = std::find_if(shot.events.begin(), shot.events.end(), [id](const ImpactEvent& e) { return e.type == ImpactType::BallPocketed && e.ballA == id; });
    if (id <= kCueBallId || drop == shot.events.end() || drop->ballB < 0 || drop->ballB >= 6) return false;
    const Vec2 pocket = geometry.pockets()[static_cast<std::size_t>(drop->ballB)].dropCenter;
    const auto awayFromPocket = [&](const Vec3& p) { return std::hypot(p.x - pocket.x, p.z - pocket.z); };
    // Rattling in the jaws is no bank
    const double length = geometry.spec().playLength;
    if (std::any_of(shot.events.begin(), drop, [&](const ImpactEvent& e) { return e.type == ImpactType::BallCushion && e.ballA == id && awayFromPocket(e.position) > 0.15 * length; })) return true;
    const Vec3 &white = before.cueBall().pos, &ball = before.balls[static_cast<std::size_t>(id)].pos;
    const double ax = ball.x - white.x, az = ball.z - white.z, bx = pocket.x - ball.x, bz = pocket.z - ball.z;
    const double a = std::hypot(ax, az), b = std::hypot(bx, bz);
    if (a <= 0.0 || b <= 0.0) return false;
    const double straight = std::max((ax * bx + az * bz) / (a * b), 0.25); // 1 in line, less the finer the cut
    // The longer each way and the finer the cut, the harder. Half the table and half again, in line: 0.25
    return a * b / (length * length * straight) > 0.22;
}

} // namespace snooker::rooms
