#include "app/launch_options.hpp"
#include "app/rooms/letters.hpp"
#include "app/rooms/room_art.hpp"
#include "app/rooms/room_choice.hpp"
#include "app/rooms/room_looks.hpp"
#include "app/rooms/room_pictures.hpp"
#include "app/rooms/room_shade.hpp"
#include "app/settings_io.hpp"
#include "app/text/strings.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace snooker;
using namespace snooker::rooms;

TEST_CASE("Club rooms: each has its word and its light", "[clubrooms]") {
    std::set<std::string> words;
    for (int i = 0; i < kRooms; ++i) {
        const Room room = static_cast<Room>(i);
        CAPTURE(wordOf(room));
        words.emplace(wordOf(room));
        CHECK(roomNamed(wordOf(room)) == room);
        const Light& l = lightOf(room);
        REQUIRE(l.count >= 0);
        REQUIRE(l.count <= kGlows);
        CHECK(l.exposure > 0.0f);
        CHECK(l.around >= 0.6f); // However dim, the room can still be seen
        CHECK(l.around <= 1.0f);
        // The cloth is lit about as brightly in all of them, and nearly white
        const float most = std::max({l.radiance.x, l.radiance.y, l.radiance.z}), least = std::min({l.radiance.x, l.radiance.y, l.radiance.z});
        CHECK(most <= 5.0f);
        CHECK(least >= 3.8f);
        for (int g = 0; g < l.count; ++g) {
            const Glow& glow = l.glows[static_cast<std::size_t>(g)];
            CHECK(glow.size > 0.0f);
            CHECK(std::fabs(glow.at.x) <= 7.5f); // Inside the room
            CHECK(std::fabs(glow.at.z) <= 9.0f);
            CHECK(glow.at.y >= 0.0f);
            CHECK(glow.at.y <= 4.6f);
        }
    }
    CHECK(words.size() == kRooms);
    CHECK_FALSE(roomNamed("cellar"));
    CHECK_FALSE(roomNamed(""));
    CHECK_FALSE(lightOf(Room::Plain).mirrors); // As it always was, until one is chosen
    CHECK(lightOf(Room::Plain).count == 0);
    CHECK(lightOf(Room::Club).around < 1.0f); // The table stands out in the bar
    CHECK(lightOf(Room::Arena).around == 1.0f);
}

TEST_CASE("Club rooms: chosen on the command line", "[clubrooms]") {
    const auto parse = [](std::initializer_list<const char*> words, app::LaunchOptions& o) {
        std::vector<std::string> args{"3d-pool"};
        args.insert(args.end(), words.begin(), words.end());
        std::vector<char*> argv;
        for (std::string& a : args) argv.push_back(a.data());
        return app::parseLaunchOptions(static_cast<int>(argv.size()), argv.data(), o);
    };
    app::LaunchOptions o;
    CHECK(o.room.empty());
    CHECK(parse({"--room", "Loft"}, o).empty());
    CHECK(o.room == "loft");
    CHECK_FALSE(parse({"--room", "cellar"}, o).empty());
    CHECK_FALSE(parse({"--room"}, o).empty());
}

TEST_CASE("Club rooms: what is painted on the walls", "[clubrooms]") {
    constexpr int w = 256;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kArts; ++i) {
        const Art art = static_cast<Art>(i);
        CAPTURE(i);
        const Picture p = paint(art, w);
        const Size size = sizeOf(art);
        REQUIRE(p.w == w);
        CHECK(std::abs(static_cast<float>(p.h) - w * size.high / size.wide) <= 1.0f);
        REQUIRE(p.rgba.size() == static_cast<std::size_t>(p.w) * static_cast<std::size_t>(p.h) * 4);
        CHECK(paint(art, w).rgba == p.rgba); // The same every time
        std::set<uint32_t> colours;
        bool solid = true;
        for (std::size_t k = 0; k < p.rgba.size(); k += 4) {
            solid = solid && p.rgba[k + 3] == 255;
            colours.insert(static_cast<uint32_t>(p.rgba[k]) << 16 | static_cast<uint32_t>(p.rgba[k + 1]) << 8 | p.rgba[k + 2]);
        }
        CHECK(solid != clear(art));
        if (art != Art::Beam) CHECK(colours.size() > 20);
        const auto alpha = [&](int x, int y) { return p.rgba[(static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)) * 4 + 3]; };
        if (clear(art) && art != Art::Beam) // A glow never ends in a line
            for (int x = 0; x < w; ++x) CHECK((alpha(x, 0) < 6 && alpha(x, p.h - 1) < 6));
        if (repeats(art)) { // The right edge goes on into the left as any column does into the next
            const auto step = [&](int a, int b) {
                double sum = 0.0;
                for (int y = 0; y < p.h; ++y)
                    for (int c = 0; c < 3; ++c) sum += std::abs(p.rgba[static_cast<std::size_t>((y * w + a) * 4 + c)] - p.rgba[static_cast<std::size_t>((y * w + b) * 4 + c)]);
                return sum / (p.h * 3);
            };
            double most = 0.0;
            for (int x = 1; x < w; ++x) most = std::max(most, step(x - 1, x));
            CHECK(step(w - 1, 0) <= most + 1.0);
        }
    }
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(20));
}

TEST_CASE("Club rooms: the letters of the signs", "[clubrooms]") {
    float name = 0.0f, one = 0.0f;
    letters::textDistance("BLACK EIGHT", 0.0f, 0.0f, &name);
    letters::textDistance("B", 0.0f, 0.0f, &one);
    CHECK(name > 5.0f * one);
    CHECK(letters::glyphDistance('I', 0.12f, 0.5f) < 1e-4f); // On its stroke
    CHECK(letters::glyphDistance('I', 0.42f, 0.5f) > 0.29f);
    CHECK(std::fabs(letters::textDistance("8", 0.30f, 0.0f) - letters::glyphDistance('8', 0.30f, 0.0f)) < 0.05f);
}

TEST_CASE("Club rooms: each kind of match has its own", "[clubrooms]") {
    CHECK(suggested(Place::Ranked) == Room::Arena);
    CHECK(suggested(Place::Online) == Room::Club);
    CHECK(suggested(Place::Quick) == Room::Club);
    CHECK(suggested(Place::Story) == Room::Club);
    CHECK(suggested(Place::Practice) == Room::Loft);
    CHECK(suggested(Place::Training) == Room::Studio);
    // The career begins in the club and ends in front of a crowd
    CHECK(suggested(Place::Career, 0) == Room::Club);
    CHECK(suggested(Place::Career, 1) == Room::Loft);
    CHECK(suggested(Place::Career, 2) == Room::Arena);
    CHECK(suggested(Place::Career, 3) == Room::Arena);

    Choices mine{};
    for (int i = 0; i < kPlaces; ++i) CHECK(roomFor(mine, static_cast<Place>(i)) == suggested(static_cast<Place>(i)));
    pick(mine, Place::Ranked, Room::Plain); // For ranked matches alone
    CHECK(roomFor(mine, Place::Ranked) == Room::Plain);
    CHECK(roomFor(mine, Place::Online) == Room::Club);
    CHECK_FALSE(everywhere(mine, Room::Plain));
    pick(mine, Place::Career, Room::Studio); // At every stage
    for (int stage = 0; stage < 4; ++stage) CHECK(roomFor(mine, Place::Career, stage) == Room::Studio);
    pickEverywhere(mine, Room::Loft);
    CHECK(everywhere(mine, Room::Loft));
    for (int i = 0; i < kPlaces; ++i) CHECK(roomFor(mine, static_cast<Place>(i), 3) == Room::Loft);
}

TEST_CASE("Club rooms: named in both languages", "[clubrooms]") {
    const text::Language before = text::language();
    for (const text::Language l : {text::Language::English, text::Language::Chinese}) {
        text::setLanguage(l);
        std::set<std::string> rooms, places;
        for (int i = 0; i < kRooms; ++i) rooms.emplace(nameOf(static_cast<Room>(i)));
        for (int i = 0; i < kPlaces; ++i) places.emplace(nameOf(static_cast<Place>(i)));
        CHECK((rooms.size() == kRooms && places.size() == kPlaces));
    }
    text::setLanguage(before);
}

TEST_CASE("Club rooms: the choice is kept in the settings", "[clubrooms][settings]") {
    app::AppSettings s;
    CHECK((s.rooms == Choices{}));
    CHECK((app::parseSettings(app::serializeSettings(s)).rooms == Choices{}));
    pick(s.rooms, Place::Ranked, Room::Loft);
    pick(s.rooms, Place::Training, Room::Plain);
    const std::string text = app::serializeSettings(s);
    CHECK(text.find("[rooms]\nquick=auto\nranked=loft\n") != std::string::npos);
    CHECK((app::parseSettings(text).rooms == s.rooms));
    std::vector<std::string> warnings;
    const auto odd = app::parseSettings("[rooms]\nranked=cellar\nonline=ARENA\nattic=club\n", &warnings);
    CHECK_FALSE(odd.rooms[static_cast<std::size_t>(Place::Ranked)]);
    CHECK((odd.rooms[static_cast<std::size_t>(Place::Online)] == Room::Arena));
    CHECK(warnings.size() == 2);
}

TEST_CASE("Club rooms: what has to be painted for each", "[clubrooms]") {
    std::set<Art> all;
    std::size_t count = 0;
    for (int i = 0; i < kRooms; ++i)
        for (const Art art : artOf(static_cast<Room>(i))) {
            CHECK((widthOf(art) >= 128 && widthOf(art) <= 2048));
            all.insert(art);
            ++count;
        }
    CHECK(artOf(Room::Plain).empty());
    CHECK(all.size() == kArts);
    CHECK(count == kArts);
}

TEST_CASE("Club rooms: painted ahead, one at a time", "[clubrooms]") {
    Pictures p;
    CHECK(p.ready(Room::Plain));
    CHECK_FALSE(p.ready(Room::Studio));
    p.later(Room::Studio);
    p.later(Room::Arena);
    p.later(Room::Studio); // Asked for twice
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (!(p.ready(Room::Studio) && p.ready(Room::Arena)) && std::chrono::steady_clock::now() < end) {
        p.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    REQUIRE((p.ready(Room::Studio) && p.ready(Room::Arena)));
    CHECK(p.get(Art::Columns).rgba == evened(paint(Art::Columns, widthOf(Art::Columns)), false).rgba);
    const Picture* kept = &p.get(Art::Ribbon);
    CHECK(&p.get(Art::Ribbon) == kept);
    // Never asked for before: painted while one waits
    CHECK(p.get(Art::Leather).w == widthOf(Art::Leather));
    p.now(Room::Loft);
    for (const Art art : artOf(Room::Loft)) p.get(art);
    CHECK(p.ready(Room::Loft));
}

// One shape for all: a driver without a graphics card builds a program for every other one, most of a second each
TEST_CASE("Club rooms: the sides of a picture are powers of two", "[clubrooms]") {
    Pictures p;
    std::size_t bytes = 0;
    for (int i = 0; i < kArts; ++i) {
        CAPTURE(i);
        const Picture& pic = p.get(static_cast<Art>(i));
        CHECK((std::has_single_bit(static_cast<unsigned>(pic.w)) && std::has_single_bit(static_cast<unsigned>(pic.h))));
        CHECK((pic.w <= 2048 && pic.h <= 2048));
        REQUIRE(pic.rgba.size() == static_cast<std::size_t>(pic.w) * static_cast<std::size_t>(pic.h) * 4);
        bytes += pic.rgba.size();
    }
    CHECK(bytes < 80u * 1024u * 1024u);

    const Picture even{2, 2, std::vector<uint8_t>(16, 9)};
    CHECK(evened(even, true).rgba == even.rgba); // Left as it is
    // Three dots, red, clear and blue, become four; the clear one has no colour to give
    const Picture three{3, 1, {200, 0, 0, 255, 90, 90, 90, 0, 0, 0, 200, 255}};
    const Picture four = evened(three, false);
    REQUIRE((four.w == 4 && four.h == 1));
    CHECK((four.rgba[0] == 200 && four.rgba[3] == 255));    // The edge is the edge
    CHECK((four.rgba[4] == 200 && four.rgba[6] == 0 && four.rgba[7] < 200));
    CHECK((four.rgba[12] == 0 && four.rgba[14] == 200));
    CHECK(evened(three, true).rgba[2] > 0);                 // Edge to edge: some of the blue
}

// Low quality takes the picture there is at half its size, so that a change of quality never waits for a painter
TEST_CASE("Club rooms: a picture at half its size", "[clubrooms]") {
    // Two dots wide and three high: red beside clear, then white over black
    const Picture p{2, 3, {200, 0, 0, 255, 0, 0, 0, 0, 200, 0, 0, 255, 0, 0, 0, 0, 255, 255, 255, 255, 1, 1, 1, 255}};
    const Picture h = half(p);
    REQUIRE((h.w == 1 && h.h == 1));
    CHECK(h.rgba == std::vector<uint8_t>{200, 0, 0, 128}); // What is clear has no colour to give

    const Picture bar = half(paint(Art::Bar, widthOf(Art::Bar)));
    const Picture painted = paint(Art::Bar, widthOf(Art::Bar) / 2);
    REQUIRE((bar.w == painted.w && std::abs(bar.h - painted.h) <= 1));
    double off = 0.0;
    const std::size_t n = std::min(bar.rgba.size(), painted.rgba.size());
    for (std::size_t i = 0; i < n; ++i) off += std::abs(int{bar.rgba[i]} - int{painted.rgba[i]});
    CHECK(off / static_cast<double>(n) < 12.0); // The same picture to the eye
}

TEST_CASE("Club rooms: shadows under the furniture", "[clubrooms]") {
    const std::array things{Footprint{.x = -4.0f, .z = 2.0f, .halfX = 0.8f, .halfZ = 1.4f, .soft = 0.3f, .depth = 0.6f},
                            Footprint{.x = 3.0f, .z = -5.0f, .halfX = 0.4f, .halfZ = 0.4f, .soft = 0.2f, .depth = 0.5f, .round = true}};
    const Picture p = shadeOf(things, 7.5f, 9.0f, 300);
    REQUIRE((p.w == 300 && p.h == 360));
    const auto dark = [&](float x, float z) {
        const int col = static_cast<int>((x / 7.5f + 1.0f) * 150.0f), row = static_cast<int>((z / 9.0f + 1.0f) * 180.0f);
        return p.rgba[static_cast<std::size_t>(row * p.w + col) * 4 + 3];
    };
    CHECK(std::abs(dark(-4.0f, 2.0f) - 153) < 3);
    CHECK((dark(-4.8f, 2.0f) > 40 && dark(-4.8f, 2.0f) < 110)); // Half way out at its edge
    CHECK(dark(-5.4f, 2.0f) == 0);
    CHECK(dark(0.0f, 0.0f) == 0);
    CHECK(std::abs(dark(3.0f, -5.0f) - 128) < 3);
    CHECK(dark(3.36f, -4.64f) < 40); // Round: nothing at the corner
    CHECK(p.rgba[0] == 0);
}

TEST_CASE("Club rooms: a pool of light ends without a line", "[clubrooms]") {
    const Picture p = softSpot(64);
    const auto alpha = [&](int x, int y) { return p.rgba[static_cast<std::size_t>(y * 64 + x) * 4 + 3]; };
    CHECK(alpha(32, 32) > 240);
    for (int i = 0; i < 64; ++i) CHECK((alpha(i, 0) < 3 && alpha(0, i) < 3 && alpha(63, i) < 3));
    for (int x = 33; x < 64; ++x) CHECK(alpha(x, 32) <= alpha(x - 1, 32));
}
