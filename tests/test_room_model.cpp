#include "app/renderer/room_model.hpp"
#include "app/renderer/view_box.hpp"
#include "app/rooms/room_looks.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>

using namespace snooker;
using namespace snooker::renderer;

namespace {
double mean(const RoomModelPart& p, bool (*in)(float x, float z)) { // How much light its points give, 0 to 1
    double sum = 0.0, n = 0.0;
    for (std::size_t i = 0; i * 3 < p.positions.size(); ++i)
        if (in(p.positions[i * 3], p.positions[i * 3 + 2])) sum += std::pow(p.light[i * 4 + 1] / 255.0, 2.2), n += 1.0;
    return n > 0.0 ? sum / n : -1.0;
}
} // namespace

TEST_CASE("The arena's model is whole, light enough to draw, and inside its walls", "[renderer][room_model]") {
    const auto& room = arenaModel();
    REQUIRE(room.has_value());
    std::map<RoomPiece, std::size_t> triangles;
    std::size_t shown = 0;
    for (const auto& part : *room) {
        const std::size_t n = part.positions.size() / 3;
        REQUIRE(n > 0);
        REQUIRE(n <= 65535);
        REQUIRE(part.light.size() == n * 4);
        REQUIRE(part.indices.size() % 3 == 0);
        CHECK(*std::max_element(part.indices.begin(), part.indices.end()) < n);
        const ViewBox b = boxAround(part.positions);
        CHECK(b.low[0] > -7.7f);
        CHECK(b.high[0] < 7.7f);
        CHECK(b.low[2] > -9.2f);
        CHECK(b.high[2] < 9.2f);
        CHECK(b.low[1] > -0.1f);
        CHECK(b.high[1] < 4.7f);
        triangles[part.piece] += part.indices.size() / 3;
        if (part.piece != RoomPiece::CarpetSnooker && part.piece != RoomPiece::CarpetAmerican) shown += part.indices.size() / 3;
    }
    CHECK(triangles.size() == static_cast<std::size_t>(RoomPiece::Count));
    CHECK(shown > 60000);
    CHECK(shown < 150000);
}

TEST_CASE("The stage is free for the table, and the carpet has the shadow of the right one", "[renderer][room_model]") {
    const auto& room = arenaModel();
    REQUIRE(room.has_value());
    for (const auto& part : *room) {
        if (part.piece >= RoomPiece::CarpetChinese) continue;
        bool free = true;
        for (std::size_t i = 0; i < part.positions.size(); i += 3)
            free = free && !(std::abs(part.positions[i]) < 2.4f && std::abs(part.positions[i + 2]) < 3.3f && part.positions[i + 1] > -0.01f && part.positions[i + 1] < 3.0f);
        CHECK(free);
    }
    const auto carpet = [&](TableKind kind) { return *std::find_if(room->begin(), room->end(), [&](const auto& p) { return p.piece == carpetUnder(kind); }); };
    const auto under = [](float x, float z) { return std::abs(x) < 0.3f && std::abs(z) < 0.8f; };
    const auto beside = [](float x, float z) { return std::abs(x) > 1.3f && std::abs(x) < 1.8f && std::abs(z) < 0.8f; };
    for (const TableKind kind : {TableKind::Chinese, TableKind::Snooker, TableKind::American}) CHECK(mean(carpet(kind), under) < 0.6 * mean(carpet(kind), beside));
    // The snooker table is longer: where its end stands, the others leave the carpet lit
    const auto end = [](float x, float z) { return std::abs(x) < 0.4f && std::abs(z) > 1.5f && std::abs(z) < 1.8f; };
    CHECK(mean(carpet(TableKind::Snooker), end) < 0.8 * mean(carpet(TableKind::Chinese), end));
}

TEST_CASE("A broken room file is refused", "[renderer][room_model]") {
    const auto file = room_files::arena();
    std::vector<uint8_t> bytes(file.begin(), file.end());
    REQUIRE(readRoomModel(bytes).has_value());
    auto cut = bytes;
    cut.resize(cut.size() / 2);
    CHECK_FALSE(readRoomModel(cut).has_value());
    auto other = bytes;
    other[3] = '9';
    CHECK_FALSE(readRoomModel(other).has_value());
    CHECK_FALSE(readRoomModel(std::vector<uint8_t>{}).has_value());
}
