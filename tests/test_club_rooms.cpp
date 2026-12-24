#include "app/launch_options.hpp"
#include "app/rooms/letters.hpp"
#include "app/rooms/room_art.hpp"
#include "app/rooms/room_looks.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <string>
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
        const bool clear = art == Art::Beam || art == Art::NeonEight || art == Art::NeonShot || art == Art::NeonName;
        std::set<uint32_t> colours;
        bool solid = true;
        for (std::size_t k = 0; k < p.rgba.size(); k += 4) {
            solid = solid && p.rgba[k + 3] == 255;
            colours.insert(static_cast<uint32_t>(p.rgba[k]) << 16 | static_cast<uint32_t>(p.rgba[k + 1]) << 8 | p.rgba[k + 2]);
        }
        CHECK(solid != clear);
        if (art != Art::Beam) CHECK(colours.size() > 20);
        const auto alpha = [&](int x, int y) { return p.rgba[(static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)) * 4 + 3]; };
        if (clear && art != Art::Beam) // A glow never ends in a line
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
