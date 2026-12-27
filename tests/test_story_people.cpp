// The people of the stories: everyone has a picture of their own, and nobody has a face.
#include "app/story/people.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>

using namespace snooker;
using namespace snooker::story;

namespace {
constexpr int kHigh = 360;
// The parts over each other, as somebody at rest looks.
cues::Picture together(const cues::Picture& parts) {
    cues::Picture p{parts.w / kPersonParts, parts.h, {}};
    p.rgba.resize(static_cast<std::size_t>(p.w) * static_cast<std::size_t>(p.h) * 4);
    for (int part = 0; part < kPersonParts; ++part)
        for (int y = 0; y < p.h; ++y)
            for (int x = 0; x < p.w; ++x) {
                const uint8_t* from = &parts.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(parts.w) + static_cast<std::size_t>(part * p.w + x)) * 4];
                uint8_t* to = &p.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(p.w) + static_cast<std::size_t>(x)) * 4];
                const int a = from[3], under = to[3] * (255 - a) / 255, all = a + under;
                for (int c = 0; c < 3 && all > 0; ++c) to[c] = static_cast<uint8_t>((from[c] * a + to[c] * under + all / 2) / all);
                to[3] = static_cast<uint8_t>(all);
            }
    return p;
}
std::vector<cues::Picture> cast() {
    std::vector<cues::Picture> all;
    for (int i = 1; i < kCast; ++i) all.push_back(together(paintPerson(static_cast<Who>(i), kHigh)));
    return all;
}
} // namespace

TEST_CASE("Story people: everyone fills their picture, and no two are alike", "[story][people]") {
    const auto all = cast();
    for (std::size_t i = 0; i < all.size(); ++i) {
        CAPTURE(i + 1);
        const auto& p = all[i];
        CHECK((p.h == kHigh && p.w == static_cast<int>(kHigh * kPersonWide + 0.5f)));
        const auto alpha = [&](int x, int y) { return p.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(p.w) + static_cast<std::size_t>(x)) * 4 + 3]; };
        CHECK((alpha(2, 2) == 0 && alpha(p.w - 3, 2) == 0));   // Clear round them
        CHECK((alpha(p.w / 2, p.h - 1) == 255 && alpha(p.w / 2, p.h / 3) == 255));
        for (std::size_t j = 0; j < i; ++j) {
            int other = 0;
            for (std::size_t k = 0; k < p.rgba.size(); k += 4)
                other += std::abs(p.rgba[k] - all[j].rgba[k]) + std::abs(p.rgba[k + 1] - all[j].rgba[k + 1]) + std::abs(p.rgba[k + 2] - all[j].rgba[k + 2]) > 60;
            CAPTURE(j + 1);
            CHECK(other > p.w * p.h / 6);
        }
    }
}

TEST_CASE("Story people: nothing where the eyes and the nose would be", "[story][people]") {
    const auto all = cast();
    for (std::size_t i = 0; i < all.size(); ++i) {
        CAPTURE(i + 1);
        const auto& p = all[i];
        const cues::Rgb skin = skinOf(static_cast<Who>(i + 1)), shade = shadeOf(static_cast<Who>(i + 1));
        const auto within = [](uint8_t v, uint8_t a, uint8_t b) { return v + 2 >= std::min(a, b) && v <= std::max(a, b) + 2; };
        int strange = 0;
        for (int y = (188 - 20) * kHigh / 500; y < (212 - 20) * kHigh / 500; ++y)
            for (int x = (156 - 30) * kHigh / 500; x < (248 - 30) * kHigh / 500; ++x) {
                const uint8_t* c = &p.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(p.w) + static_cast<std::size_t>(x)) * 4];
                strange += !(within(c[0], skin.r, shade.r) && within(c[1], skin.g, shade.g) && within(c[2], skin.b, shade.b));
            }
        CHECK(strange == 0);
    }
}

TEST_CASE("Story people: the head is apart from the body, and covers the neck when it tilts", "[story][people]") {
    for (int i = 1; i < kCast; ++i) {
        CAPTURE(i);
        const cues::Picture p = paintPerson(static_cast<Who>(i), kHigh);
        const int w = p.w / kPersonParts;
        CHECK((p.w == w * kPersonParts && p.h == kHigh));
        const auto alpha = [&](int part, float x, float y) {
            return p.rgba[(static_cast<std::size_t>(y * static_cast<float>(p.h - 1)) * static_cast<std::size_t>(p.w) + static_cast<std::size_t>(part * w) + static_cast<std::size_t>(x * static_cast<float>(w - 1))) * 4 + 3];
        };
        CHECK((alpha(2, 0.5f, 0.35f) == 255 && alpha(2, 0.5f, 0.95f) == 0)); // The face, and nothing on the chest
        CHECK((alpha(1, 0.5f, 0.95f) == 255 && alpha(1, 0.5f, 0.35f) == 0));
        CHECK((alpha(1, kNeckX, kNeckY) == 255 && alpha(1, kNeckX, kNeckY - 0.06f) == 255)); // The neck goes on under the chin
    }
}

TEST_CASE("Story people: quick to paint, and small enough to keep", "[story][people]") {
    const auto from = std::chrono::steady_clock::now();
    for (const Who who : {Who::Wen, Who::Tomas, Who::Ostrow, Who::Ines}) paintPerson(who, 720);
    CHECK(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() < 4 * 30.0 * 4); // 30 ms each on a free computer, about 9 here
    // The six heroes side by side on a screen 1440 high: one large, five smaller
    const auto bytes = [](float shown) { return 4.0 * kPersonParts * personHeight(shown) * personHeight(shown) * kPersonWide; };
    CHECK(bytes(941.0f) + 5.0 * bytes(706.0f) <= 32.0 * 1024 * 1024);
    CHECK(personHeight(100000.0f) == 960);
    CHECK(personHeight(700.0f) >= 700);
}
