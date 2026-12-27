#include "app/audio/mixer.hpp"
#include "app/audio/room_synth.hpp"
#include "app/rooms/room_sound.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>

using namespace snooker;
using audio::Clapping;
using rooms::Event;
using rooms::Room;

namespace {

double loudness(const audio::WideSound& s, double from, double to) {
    const auto a = static_cast<std::size_t>(from * audio::kSampleRate) * 2, b = std::min(s.samples.size(), static_cast<std::size_t>(to * audio::kSampleRate) * 2);
    double e = 0.0;
    for (std::size_t i = a; i < b; ++i) e += std::pow(s.samples[i] / 32767.0, 2.0);
    return std::sqrt(e / static_cast<double>(b - a));
}

double rmsOf(audio::Mixer& m, double seconds) {
    std::vector<float> out(static_cast<std::size_t>(seconds * audio::kSampleRate) * 2);
    m.render(out.data(), out.size() / 2);
    double e = 0.0;
    for (const float v : out) e += v * v;
    return std::sqrt(e / static_cast<double>(out.size()));
}

// Short stand-ins, so that nobody waits for the real ones to be made
std::unique_ptr<const audio::RoomSounds> tones() {
    auto r = std::make_unique<audio::RoomSounds>();
    const auto fill = [](audio::WideSound& s, double seconds, int value) { s.samples.assign(static_cast<std::size_t>(seconds * audio::kSampleRate) * 2, static_cast<int16_t>(value)); };
    for (auto* s : {&r->air, &r->club, &r->hall, &r->music, &r->walkOn}) fill(*s, 0.1, 8000);
    for (auto& c : r->claps)
        for (auto& take : c) fill(take, 0.5, 8000);
    return r;
}

audio::RoomLevels after(rooms::RoomSound& r, double seconds, const rooms::Now& now) {
    for (double t = 0.0; t < seconds; t += 1.0 / 60.0) r.update(1.0 / 60.0, now);
    return r.levels(1.0, 1.0);
}

} // namespace

TEST_CASE("Clapping sets in, thins out and ends in silence", "[audio][room]") {
    const audio::WideSound s = audio::applause(60, 2.0, true, 5);
    CHECK(s.samples == audio::applause(60, 2.0, true, 5).samples); // The same every time
    const double middle = loudness(s, 0.8, 1.6);
    CHECK(loudness(s, 0.0, 0.05) < 0.3 * middle);
    CHECK(loudness(s, s.seconds() - 0.3, s.seconds()) < 0.02 * middle);
    CHECK(s.seconds() < 6.0);
    CHECK(std::abs(static_cast<int>(s.samples.back())) < 40);
}

TEST_CASE("The room's voices, air and music go round without a click", "[audio][room]") {
    for (const audio::WideSound& s : {audio::roomAir(), audio::voices(6, false), audio::voices(12, true)}) {
        CHECK(s.seconds() > 5.0);
        const std::size_t n = s.samples.size();
        int most = 0;
        for (std::size_t i = 2; i < n; ++i) most = std::max(most, std::abs(s.samples[i] - s.samples[i - 2]));
        CHECK(std::abs(s.samples[0] - s.samples[n - 2]) <= most); // The seam is no bigger step than any other
        CHECK(std::abs(s.samples[1] - s.samples[n - 1]) <= most);
        CHECK(loudness(s, 0.0, s.seconds()) == Catch::Approx(0.12).margin(0.01));
    }
}

TEST_CASE("The music is loud enough, never cut off, and ends where it begins", "[audio][room]") {
    for (const audio::WideSound& s : {audio::clubMusic(), audio::walkOnMusic()}) {
        CHECK(loudness(s, 0.0, s.seconds()) == Catch::Approx(0.12).margin(0.01));
        CHECK(std::none_of(s.samples.begin(), s.samples.end(), [](int16_t v) { return std::abs(static_cast<int>(v)) > 32200; }));
        for (double t = 0.0; t + 2.0 < s.seconds(); t += 2.0) CHECK(loudness(s, t, t + 2.0) > 0.04); // No hole in it
    }
}

TEST_CASE("Without the room's sounds the mixer is as it was", "[audio][room]") {
    audio::Mixer m;
    m.setRoom({1.0f, 1.0f, 1.0f, 1.0f, 1.0f});
    m.clap(Clapping::Long, 1.0);
    CHECK(rmsOf(m, 0.5) == 0.0);
}

TEST_CASE("The room's sounds come in and leave without a step, and can be muted", "[audio][room]") {
    audio::Mixer m;
    m.setRoomSounds(tones());
    CHECK(rmsOf(m, 0.3) == 0.0); // Nothing asked for
    m.setRoom({0.0f, 0.2f, 0.0f, 0.0f, 0.0f});
    std::vector<float> out(audio::kSampleRate * 2);
    m.render(out.data(), out.size() / 2);
    double step = 0.0;
    for (std::size_t i = 2; i < out.size(); ++i) step = std::max(step, static_cast<double>(std::abs(out[i] - out[i - 2])));
    CHECK(step < 0.0005);
    CHECK(out.back() == Catch::Approx(0.2 * 8000 / 32767.0).margin(0.001));
    m.setRoom({});
    rmsOf(m, 2.0);
    CHECK(rmsOf(m, 0.2) == 0.0);
    m.setRoom({0.0f, 0.2f, 0.0f, 0.0f, 0.0f});
    rmsOf(m, 1.0);
    m.setMuted(true);
    rmsOf(m, 0.1);
    CHECK(rmsOf(m, 0.2) == 0.0);
}

TEST_CASE("Clapping is heard once, as loud as asked", "[audio][room]") {
    const auto played = [](double volume) {
        audio::Mixer m;
        m.setRoomSounds(tones());
        m.clap(Clapping::Warm, volume);
        const double loud = rmsOf(m, 0.4);
        rmsOf(m, 0.2);
        CHECK(rmsOf(m, 0.3) == 0.0); // Over
        return loud;
    };
    CHECK(played(1.0) == Catch::Approx(2.0 * played(0.5)).epsilon(0.02));
    CHECK(played(0.0) == 0.0);
}

TEST_CASE("A hall falls silent for the shot and talks between the racks", "[room]") {
    rooms::RoomSound r;
    const double between = after(r, 12.0, {Room::Arena, true, true, false, false}).hall;
    CHECK(between > 0.0);
    CHECK(after(r, 3.0, {Room::Arena, true, true, true, false}).hall < 0.15 * between);
    CHECK(after(r, 1.0, {Room::Arena, true, true, false, false}).hall < 0.6 * between); // Talk comes back slowly
    // Nobody watches practice
    CHECK(after(r, 10.0, {Room::Arena, true, false, false, false}).hall == 0.0);
}

TEST_CASE("A club goes on talking while somebody plays", "[room]") {
    rooms::RoomSound r;
    const double between = after(r, 12.0, {Room::Club, true, true, false, false}).club;
    const double playing = after(r, 5.0, {Room::Club, true, true, true, false}).club;
    CHECK(playing < between);
    CHECK(playing > 0.5 * between);
    CHECK(r.levels(1.0, 1.0).hall == 0.0f);
}

TEST_CASE("Music plays in the menus, never over a match in the hall, and walks the players in", "[room]") {
    rooms::RoomSound r;
    CHECK(after(r, 8.0, {Room::Arena, false, false, false, false}).music > 0.0);
    CHECK(after(r, 8.0, {Room::Arena, true, true, true, false}).music == 0.0);
    CHECK(r.levels(1.0, 1.0).walkOn == 0.0f);
    CHECK(after(r, 2.0, {Room::Arena, true, true, false, true}).walkOn > 0.4);
    CHECK(after(r, 14.0, {Room::Arena, true, true, true, false}).walkOn == 0.0);
    // Only a hall has a walk-on
    rooms::RoomSound club;
    CHECK(after(club, 2.0, {Room::Club, true, true, false, true}).walkOn == 0.0);
}

TEST_CASE("At volume 0 the room and its music are off", "[room]") {
    rooms::RoomSound r;
    after(r, 5.0, {Room::Arena, true, true, false, true});
    const audio::RoomLevels off = r.levels(0.0, 0.0);
    CHECK((off.air == 0.0f && off.club == 0.0f && off.hall == 0.0f && off.music == 0.0f && off.walkOn == 0.0f));
}

TEST_CASE("People clap where there are people, and longest for the match", "[room]") {
    CHECK(rooms::clapsFor(Room::Arena, Event::Match) == Clapping::Long);
    CHECK(rooms::clapsFor(Room::Arena, Event::Rack) == Clapping::Warm);
    CHECK(rooms::clapsFor(Room::Arena, Event::FineShot) == Clapping::Polite);
    CHECK(rooms::clapsFor(Room::Club, Event::Match) == Clapping::Few);
    CHECK_FALSE(rooms::clapsFor(Room::Club, Event::FineShot));
    CHECK_FALSE(rooms::clapsFor(Room::Loft, Event::Match));
    CHECK_FALSE(rooms::clapsFor(Room::Plain, Event::Match));
    CHECK_FALSE(rooms::clapsFor(Room::Studio, Event::Match));
}

TEST_CASE("A hall claps for a long pot or a bank, not for a tap-in", "[room]") {
    const TableGeometry g{};
    const double half = g.spec().playLength / 2.0;
    const Vec2 pocket = [&] { // The corner towards +x, +z
        Vec2 best{};
        for (const PocketZone& p : g.pockets())
            if (p.dropCenter.x > best.x && p.dropCenter.z > 0.5 * half) best = p.dropCenter;
        return best;
    }();
    int corner = 0;
    for (const PocketZone& p : g.pockets())
        if (p.dropCenter.x == pocket.x && p.dropCenter.z == pocket.z) corner = p.index;
    TableState before{};
    ShotTelemetry shot{};
    shot.firstHitBallId = 3;
    shot.events = {{ImpactType::BallBall, 0.1, 0, 3, 0.2, {}}, {ImpactType::BallPocketed, 0.9, 3, corner, 0.0, {pocket.x, 0.0, pocket.z}}};
    const auto worth = [&](double x, double z, double cx, double cz) {
        before.balls[3].pos = {x, 0.0, z};
        before.balls[0].pos = {cx, 0.0, cz};
        return rooms::fineShot(before, shot, g);
    };
    CHECK_FALSE(worth(pocket.x - 0.2, pocket.z - 0.2, pocket.x - 0.5, pocket.z - 0.5)); // A tap-in
    CHECK(worth(0.1, 0.0, -0.45, -half + 0.05));                                         // The length of the table
    // The same tap-in after a cushion far from the pocket
    shot.events.insert(shot.events.begin() + 1, {ImpactType::BallCushion, 0.5, 3, 0, 0.1, {-0.6, 0.0, 0.0}});
    CHECK(worth(pocket.x - 0.2, pocket.z - 0.2, pocket.x - 0.5, pocket.z - 0.5));
    // ... but not after a rattle beside it
    shot.events[1].position = {pocket.x - 0.05, 0.0, pocket.z - 0.05};
    CHECK_FALSE(worth(pocket.x - 0.2, pocket.z - 0.2, pocket.x - 0.5, pocket.z - 0.5));
    // Another ball that dropped by luck
    shot.events.erase(shot.events.begin() + 1);
    shot.firstHitBallId = 5;
    CHECK_FALSE(worth(0.1, 0.0, -0.45, -half + 0.05));
}
