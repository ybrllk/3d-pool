#include "app/app_settings.hpp"
#include "app/inflate.hpp"
#include "app/renderer/table_model.hpp"
#include "app/renderer/table_model_data.hpp"
#include "app/renderer/view_box.hpp"
#include "core/ruleset.hpp"
#include "core/table_geometry.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <string>
#include <vector>

using namespace snooker;
using namespace snooker::renderer;
using app::GraphicsQuality;
using app::presetFor;
using Catch::Matchers::WithinAbs;

namespace {
const PocketSize kSizes[] = {PocketSize::Pro, PocketSize::Club, PocketSize::Standard};
TableSpec chinese(PocketSize size, GameRulesetType game = GameRulesetType::Heyball) { return tableSpecFor(game, TableSizeOption{}, size); }

struct P { float x, y, z; };
std::vector<P> points(const TableModel& m, TablePiece piece) {
    std::vector<P> out;
    for (const auto& part : m.parts)
        if (part.piece == piece)
            for (std::size_t i = 0; i + 2 < part.positions.size(); i += 3) out.push_back({part.positions[i], part.positions[i + 1], part.positions[i + 2]});
    return out;
}
} // namespace

TEST_CASE("Unpacking gives back what was packed", "[inflate]") {
    // "Black Eight Black Eight Black Eight" with fixed codes and a copy
    const std::vector<uint8_t> packed{0x73, 0xca, 0x49, 0x4c, 0xce, 0x56, 0x70, 0xcd, 0x4c, 0xcf, 0x28, 0x51, 0x70, 0xc2, 0xce, 0x06, 0x00};
    const auto text = inflate(packed, 35);
    REQUIRE(text.has_value());
    CHECK(std::string(text->begin(), text->end()) == "Black Eight Black Eight Black Eight");

    CHECK_FALSE(inflate(packed, 34).has_value()); // More comes out than was said
    CHECK_FALSE(inflate(packed, 36).has_value());
    auto cut = packed;
    cut.resize(9);
    CHECK_FALSE(inflate(cut, 35).has_value());
    CHECK_FALSE(inflate(std::vector<uint8_t>{0x07}, 1).has_value()); // No such kind of block
}

TEST_CASE("Every Chinese game has a table model with its own pockets, and no other table has one", "[renderer][table_model]") {
    for (const GameRulesetType game : {GameRulesetType::Heyball, GameRulesetType::ChineseNineBall})
        for (const PocketSize size : kSizes) {
            const auto m = tableModelFor(chinese(size, game));
            REQUIRE(m.has_value());
            CHECK_THAT(m->cornerMouth, WithinAbs(chinese(size, game).cornerMouthWidth, 1e-5));
            CHECK_THAT(m->middleMouth, WithinAbs(chinese(size, game).middleMouthWidth, 1e-5));
        }
    CHECK_FALSE(tableModelFor(tableSpecFor(GameRulesetType::NineBall, TableSizeOption{}, PocketSize::Standard)).has_value());
    CHECK_FALSE(tableModelFor(tableSpecFor(GameRulesetType::AmericanEightBall, TableSizeOption{}, PocketSize::Standard)).has_value());
    CHECK_FALSE(tableModelFor(tableSpecFor(GameRulesetType::Snooker, TableSizeOption{}, PocketSize::Standard)).has_value());
    TableSpec other = chinese(PocketSize::Standard);
    other.cornerMouthWidth += 0.002; // Nobody has made that one
    CHECK_FALSE(tableModelFor(other).has_value());
}

TEST_CASE("The table model is whole: every piece is there, in order, and fits the graphics card's small indices", "[renderer][table_model]") {
    for (const PocketSize size : kSizes) {
        const auto m = tableModelFor(chinese(size));
        REQUIRE(m.has_value());
        std::map<TablePiece, std::size_t> triangles;
        std::size_t all = 0;
        for (const auto& part : m->parts) {
            const std::size_t n = part.positions.size() / 3;
            REQUIRE(n > 0);
            REQUIRE(n <= 65535);
            REQUIRE(part.normals.size() == n * 3);
            REQUIRE(part.uvs.size() == n * 2);
            REQUIRE(part.light.size() == n * 4);
            REQUIRE(part.indices.size() % 3 == 0);
            CHECK(*std::max_element(part.indices.begin(), part.indices.end()) < n);
            float worst = 0.0f;
            for (std::size_t i = 0; i < n * 3; i += 3)
                worst = std::max(worst, std::abs(std::hypot(part.normals[i], part.normals[i + 1], part.normals[i + 2]) - 1.0f));
            CHECK(worst < 1e-3f);
            triangles[part.piece] += part.indices.size() / 3;
            all += part.indices.size() / 3;
        }
        CHECK(triangles.size() == static_cast<std::size_t>(TablePiece::Count));
        CHECK(all > 200000); // The owner wants the full detail
        CHECK(all < 330000);
    }
}

TEST_CASE("The table model is as big as the table, the same on both sides, and stands on the floor", "[renderer][table_model]") {
    const TableSpec spec = chinese(PocketSize::Standard);
    const auto m = tableModelFor(spec);
    REQUIRE(m.has_value());
    const auto rail = points(*m, TablePiece::RailWood);
    float x0 = 0, x1 = 0, z0 = 0, z1 = 0, top = -1;
    for (const P& p : rail) x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), z0 = std::min(z0, p.z), z1 = std::max(z1, p.z), top = std::max(top, p.y);
    CHECK_THAT(x1, WithinAbs(spec.outerWidth * 0.5, 1e-3));
    CHECK_THAT(z1, WithinAbs(spec.outerLength * 0.5, 1e-3));
    CHECK_THAT(x0, WithinAbs(-x1, 1e-6));
    CHECK_THAT(z0, WithinAbs(-z1, 1e-6));
    CHECK_THAT(top, WithinAbs(spec.railTopY, 1e-3));
    float low = 0;
    for (const auto& part : m->parts)
        for (std::size_t i = 1; i < part.positions.size(); i += 3) low = std::min(low, part.positions[i]);
    CHECK_THAT(low, WithinAbs(spec.floorY, 3e-3));
}

TEST_CASE("The cushions a player sees are the ones the balls hit, in every pocket size", "[renderer][table_model]") {
    for (const PocketSize size : kSizes) {
        const TableGeometry geom(chinese(size));
        const auto m = tableModelFor(geom.spec());
        REQUIRE(m.has_value());
        const auto cloth = points(*m, TablePiece::Cloth);
        const float nose = static_cast<float>(geom.spec().cushionHeight);
        // A ball stops with its middle a radius from the line. The nose is higher up, where the ball is narrower: it
        // reaches in by the difference, so that a ball at rest on the cushion is seen to touch it
        const double R = geom.spec().ballRadius, reach = R - std::sqrt(R * R - (geom.spec().cushionHeight - R) * (geom.spec().cushionHeight - R));
        std::vector<P> edge;
        for (const P& p : cloth)
            if (std::abs(p.y - nose) < 1e-4f) edge.push_back(p);
        REQUIRE(edge.size() > 200);
        const auto nearest = [&](double x, double z) {
            double best = 1e9;
            for (const P& p : edge) best = std::min(best, std::hypot(p.x - x, p.z - z));
            return best;
        };
        for (const auto& r : geom.rails()) { // Both ends of each straight cushion
            CHECK(nearest(r.a.x + r.normal.x * reach, r.a.z + r.normal.z * reach) < 6e-4);
            CHECK(nearest(r.b.x + r.normal.x * reach, r.b.z + r.normal.z * reach) < 6e-4);
        }
        // The round jaws
        for (const auto& k : geom.knuckles()) {
            double closest = 1e9;
            for (const P& p : edge)
                if (std::hypot(p.x - k.center.x, p.z - k.center.z) < k.radius + 0.004) closest = std::min(closest, std::abs(std::hypot(p.x - k.center.x, p.z - k.center.z) - k.radius - reach));
            CHECK(closest < 4e-4);
        }
        // The bed is flat where balls roll, and open over each hole
        for (const P& p : cloth) {
            if (std::abs(p.x) < geom.spec().halfWidth() - 0.01 && std::abs(p.z) < geom.spec().halfLength() - 0.01 && p.y > -0.02f) CHECK(std::abs(p.y) < 1e-2f);
            for (const auto& pocket : geom.pockets())
                if (p.y > -0.003f && p.y < 0.003f) CHECK(std::hypot(p.x - pocket.dropCenter.x, p.z - pocket.dropCenter.z) > pocket.dropRadius - 0.0015);
        }
    }
}

TEST_CASE("Whoever looks down into a pocket sees its dark lining, not the carpet", "[renderer][table_model]") {
    for (const PocketSize size : kSizes) {
        const TableGeometry geom(chinese(size));
        const auto m = tableModelFor(geom.spec());
        REQUIRE(m.has_value());
        int looks = 0, through = 0;
        for (const auto& pocket : geom.pockets())
            for (int i = 0; i < 60; ++i) { // Straight down, all over the hole
                const double r = (pocket.dropRadius - 0.004) * std::sqrt((i + 0.5) / 60.0), turn = i * 2.39996;
                const double x = pocket.dropCenter.x + r * std::cos(turn), z = pocket.dropCenter.z + r * std::sin(turn);
                bool closed = false;
                for (const auto& part : m->parts)
                    for (std::size_t t = 0; t + 2 < part.indices.size() && !closed; t += 3) {
                        const auto at = [&](std::size_t k, std::size_t axis) { return static_cast<double>(part.positions[part.indices[t + k] * std::size_t{3} + axis]); };
                        // Its three sides, seen from above; only what looks up is drawn
                        const auto side = [&](std::size_t from, std::size_t to) { return (at(to, 2) - at(from, 2)) * (x - at(from, 0)) - (at(to, 0) - at(from, 0)) * (z - at(from, 2)); };
                        closed = side(0, 1) >= 0 && side(1, 2) >= 0 && side(2, 0) >= 0 && at(0, 1) > -0.3;
                    }
                ++looks;
                if (!closed) ++through;
            }
        CHECK(looks == 360);
        CHECK(through == 0);
    }
}

TEST_CASE("The light worked out beforehand is darkest inside the pockets and fullest on top of the rails", "[renderer][table_model]") {
    const auto m = tableModelFor(chinese(PocketSize::Standard));
    REQUIRE(m.has_value());
    double top = 0, topN = 0, deep = 0, deepN = 0, under = 0, underN = 0;
    for (const auto& part : m->parts)
        for (std::size_t i = 0; i < part.positions.size() / 3; ++i) {
            const float y = part.positions[i * 3 + 1], open = part.light[i * 4] / 255.0f, lamp = part.light[i * 4 + 1] / 255.0f, up = part.normals[i * 3 + 1];
            if (part.piece == TablePiece::Pearl && up > 0.99f) top += std::min(open, lamp), topN += 1;
            if (part.piece == TablePiece::PocketLining && y < -0.10f) deep += open, deepN += 1;
            if (part.piece == TablePiece::GoldSatin && y < -0.5f) under += lamp, underN += 1;
        }
    REQUIRE((topN > 0 && deepN > 0 && underN > 0));
    CHECK(top / topN > 0.85);
    CHECK(deep / deepN < 0.25);
    CHECK(under / underN < 0.5); // The table itself keeps the lamp off its legs
}

TEST_CASE("The red panels have no black patches and no stripes", "[renderer][table_model]") {
    for (const PocketSize size : kSizes) {
        const auto m = tableModelFor(chinese(size));
        REQUIRE(m.has_value());
        std::map<int, std::array<int, 2>> open; // For each height in millimetres: the darkest and the lightest point
        for (const auto& part : m->parts) {
            if (part.piece != TablePiece::Panel) continue;
            for (std::size_t i = 0; i < part.positions.size() / 3; ++i) {
                const int light = part.light[i * 4];
                auto [at, fresh] = open.try_emplace(static_cast<int>(std::lround(part.positions[i * 3 + 1] * 1000.0f)), std::array<int, 2>{light, light});
                if (!fresh) at->second = {std::min(at->second[0], light), std::max(at->second[1], light)};
            }
        }
        REQUIRE_FALSE(open.empty());
        int widest = 0;
        for (const auto& [height, range] : open) widest = std::max(widest, range[1] - range[0]);
        CHECK(widest <= 20); // Its soft curve rises by 17 at most within a millimetre
        for (auto a = open.begin(), b = std::next(a); b != open.end(); ++a, ++b)
            if (b->first - a->first <= 2) CHECK(std::abs(b->second[0] - a->second[0]) <= 24); // No stripes either
    }
}

TEST_CASE("A damaged table model is refused, not drawn", "[renderer][table_model]") {
    const auto good = table_files::standard();
    REQUIRE(readTableModel(good).has_value());
    CHECK_FALSE(readTableModel({}).has_value());
    CHECK_FALSE(readTableModel(good.first(10)).has_value());
    CHECK_FALSE(readTableModel(good.first(good.size() / 2)).has_value());
    std::vector<uint8_t> other(good.begin(), good.end());
    other[0] = 'X';
    CHECK_FALSE(readTableModel(other).has_value());
    other[0] = 'B';
    other[4] = static_cast<uint8_t>(other[4] + 1); // Says it is a byte longer
    CHECK_FALSE(readTableModel(other).has_value());
}

TEST_CASE("Only Low has the simple table", "[renderer][table_model]") {
    CHECK_FALSE(showsTableModel(presetFor(GraphicsQuality::Low).level));
    CHECK(showsTableModel(presetFor(GraphicsQuality::Medium).level));
    CHECK(showsTableModel(presetFor(GraphicsQuality::High).level));
    CHECK(showsTableModel(presetFor(GraphicsQuality::Ultra).level));
}

TEST_CASE("A part of the table is left out only when no bit of it can be in the picture", "[renderer][table_model]") {
    // A camera at the origin that looks down -z, 90 degrees wide and high, from 0.1 to 10 m
    const float n = 0.1f, f = 10.0f;
    const std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -(f + n) / (f - n), -1, 0, 0, -2 * f * n / (f - n), 0};
    const auto box = [](float x, float y, float z, float half) { return ViewBox{{x - half, y - half, z - half}, {x + half, y + half, z + half}}; };
    CHECK(mayBeSeen(box(0, 0, -3, 0.2f), m));
    CHECK(mayBeSeen(box(3.1f, 0, -3, 0.2f), m));  // Over the edge
    CHECK(mayBeSeen(box(0, 0, 0, 5.0f), m));      // All round the camera
    CHECK_FALSE(mayBeSeen(box(0, 0, 3, 0.2f), m)); // Behind
    CHECK_FALSE(mayBeSeen(box(4, 0, -3, 0.2f), m));
    CHECK_FALSE(mayBeSeen(box(-4, 0, -3, 0.2f), m));
    CHECK_FALSE(mayBeSeen(box(0, 4, -3, 0.2f), m));
    CHECK_FALSE(mayBeSeen(box(0, -4, -3, 0.2f), m));
    CHECK_FALSE(mayBeSeen(box(0, 0, -12, 0.2f), m));

    const std::vector<float> points{1, 2, 3, -1, 5, 0, 0, 0, 0};
    const ViewBox b = boxAround(points);
    CHECK(b.low == std::array<float, 3>{-1, 0, 0});
    CHECK(b.high == std::array<float, 3>{1, 5, 3});
}
