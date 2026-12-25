// What moves over a card's painting.
#include "app/card/card_motion.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>

using namespace snooker;
using card::Part;

namespace {

card::Look with(std::string_view frame, std::string_view background) {
    card::Look look{};
    look[0] = card::itemIndex(Part::Frame, frame);
    look[1] = card::itemIndex(Part::Background, background);
    return look;
}

} // namespace

TEST_CASE("Card motion: it stays on the card, and is the same for the same time", "[card]") {
    for (int b = 0; b < static_cast<int>(card::itemsOf(Part::Background).size()); ++b)
        for (int tier = 0; tier < rank::kTiers; ++tier) {
            card::Look look{};
            look[1] = b;
            CAPTURE(card::itemsOf(Part::Background)[static_cast<std::size_t>(b)].id, tier);
            bool inside = true, sane = true;
            for (double t = 0.0; t < 40.0; t += 0.37) {
                const card::Motion m = card::motionOf(look, static_cast<rank::Tier>(tier), t), again = card::motionOf(look, static_cast<rank::Tier>(tier), t);
                sane = sane && m.count == again.count && m.count <= static_cast<int>(m.all.size()) && m.flash >= 0.0f && m.flash <= 1.0f;
                for (int i = 0; i < m.count; ++i) {
                    const card::Glint& g = m.all[static_cast<std::size_t>(i)];
                    const float half = g.kind == card::Glint::Kind::Streak || g.kind == card::Glint::Kind::Light ? 0.0f : 0.5f * g.size;
                    inside = inside && g.x - half > card::kRim && g.x + half < card::kWide - card::kRim && g.y - half > card::kRim && g.y + half < card::kHigh - card::kRim;
                    sane = sane && std::isfinite(g.turn) && g.alpha > 0.0f && g.alpha <= 1.0f && g.size > 0.0f && g.x == again.all[static_cast<std::size_t>(i)].x;
                }
            }
            CHECK(inside);
            CHECK(sane);
        }
}

TEST_CASE("Card motion: the plain ones are still, the special ones move, and no flash comes too often", "[card]") {
    const auto moves = [](std::string_view background) {
        const auto a = card::motionOf(with("plain", background), rank::Tier::Gold, 3.0), b = card::motionOf(with("plain", background), rank::Tier::Gold, 3.4);
        return a.count > 0 && b.count > 0 && (a.count != b.count || a.all[0].x != b.all[0].x || a.all[0].y != b.all[0].y || a.all[0].alpha != b.all[0].alpha);
    };
    CHECK(card::motionOf(with("plain", "red"), rank::Tier::Gold, 3.0).count == 0);
    CHECK(card::motionOf(with("plain", "red"), rank::Tier::Gold, 3.0).gleam < 0.0f);
    for (const char* id : {"rank", "ink", "sky", "blossom", "thunder", "koi", "city", "lanterns"}) {
        CAPTURE(id);
        CHECK(moves(id));
    }
    int flashes = 0; // Never more than three in a second, for the sake of people who cannot stand them
    float before = 0.0f;
    for (double t = 0.0; t < 53.0; t += 0.01) {
        const float now = card::motionOf(with("plain", "thunder"), rank::Tier::Gold, t).flash;
        flashes += now > before + 0.2f;
        before = now;
    }
    CHECK((flashes >= 10 && flashes <= 22));
}

TEST_CASE("Card motion: no bright star behind the title or the name", "[card]") {
    CHECK(card::overWriting({200.0f, 75.0f}) == 1.0f);
    CHECK(card::overWriting({120.0f, 290.0f}) == 1.0f);
    CHECK(card::overWriting({280.0f, 180.0f}) == 0.0f);
    for (int tier = 0; tier < rank::kTiers; ++tier)
        for (double t = 0.0; t < 40.0; t += 0.1) {
            const card::Motion m = card::motionOf(with("plain", "rank"), static_cast<rank::Tier>(tier), t);
            for (const card::Glint& g : m.list())
                if (g.kind == card::Glint::Kind::Star || g.kind == card::Glint::Kind::Spark) REQUIRE(g.alpha <= 1.0f - 0.8f * card::overWriting({g.x, g.y}));
        }
}

TEST_CASE("Card motion: the light runs along the middle of the rim", "[card]") {
    const auto start = card::onRim(0.0f), end = card::onRim(0.9999f);
    CHECK(std::hypot(start.x - end.x, start.y - end.y) < 1.0f);
    float longest = 0.0f;
    auto last = start;
    for (int i = 1; i <= 1000; ++i) {
        const auto p = card::onRim(static_cast<float>(i) / 1000.0f);
        longest = std::max(longest, std::hypot(p.x - last.x, p.y - last.y));
        const float edge = std::min({p.x, card::kWide - p.x, p.y, card::kHigh - p.y});
        CHECK((edge > 0.4f * card::kRim && edge < card::kOuterRound));
        last = p;
    }
    CHECK(longest < 2.0f); // Without a jump
    const auto gleam = [](std::string_view frame, rank::Tier tier) { return card::motionOf(with(frame, "red"), tier, 2.0).gleam; };
    CHECK(gleam("rank", rank::Tier::Bronze) < 0.0f);
    CHECK(gleam("rank", rank::Tier::Gold) >= 0.0f);
    CHECK(gleam("scales", rank::Tier::Chalk) >= 0.0f);
}

TEST_CASE("Card picture: the rank's frame and banner are painted in its colours", "[card]") {
    const auto sum = [](const cues::Picture& p) {
        uint64_t h = 1469598103934665603ull;
        for (const uint8_t b : p.rgba) h = (h ^ b) * 1099511628211ull;
        return h;
    };
    const int frame = card::itemIndex(Part::Frame, "rank"), background = card::itemIndex(Part::Background, "rank");
    REQUIRE(frame > 0);
    REQUIRE(background > 0);
    for (int tier = 1; tier < rank::kTiers; ++tier) {
        const auto a = static_cast<rank::Tier>(tier - 1), b = static_cast<rank::Tier>(tier);
        CHECK(sum(card::paintFrame(frame, 200, a)) != sum(card::paintFrame(frame, 200, b)));
        CHECK(sum(card::paintBackground(background, 200, a)) != sum(card::paintBackground(background, 200, b)));
    }
    CHECK(sum(card::paintFrame(0, 200, rank::Tier::Chalk)) == sum(card::paintFrame(0, 200, rank::Tier::Gold))); // The others do not care
}
