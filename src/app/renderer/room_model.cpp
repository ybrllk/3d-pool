#include "app/renderer/room_model.hpp"

#include "app/inflate.hpp"
#include "app/renderer/model_reader.hpp"

#include <algorithm>
#include <array>

namespace snooker::renderer {

RoomPiece carpetUnder(TableKind table) {
    return table == TableKind::Snooker ? RoomPiece::CarpetSnooker : table == TableKind::American ? RoomPiece::CarpetAmerican : RoomPiece::CarpetChinese;
}

// The file: "BRM1", its size once unpacked, reach (m); then packed: number of parts, and for each its piece, 3 spare bytes,
// points, what its brightest stands for, indices; then columns: x, y, z (the reach = 32767), red, green, blue, indices.
std::optional<RoomModel> readRoomModel(std::span<const uint8_t> file) {
    constexpr std::size_t kHead = 12;
    ModelReader h{file};
    const bool ours = h.one<std::array<char, 4>>() == std::array<char, 4>{'B', 'R', 'M', '1'};
    const auto size = h.one<uint32_t>();
    const float reach = h.one<float>();
    if (h.bad || !ours || size > 16u << 20 || !(reach > 0.0f && reach < 30.0f)) return std::nullopt;
    const auto raw = inflate(file.subspan(kHead), size);
    if (!raw) return std::nullopt;
    ModelReader r{*raw};
    RoomModel model;
    const auto count = r.one<uint32_t>();
    for (uint32_t p = 0; p < count && !r.bad; ++p) {
        RoomModelPart part;
        const auto piece = r.one<uint8_t>();
        r.one<uint8_t>();
        r.one<uint16_t>();
        const auto n = r.one<uint32_t>();
        part.bright = r.one<float>();
        const auto corners = r.one<uint32_t>();
        if (r.bad || piece >= static_cast<uint8_t>(RoomPiece::Count) || n == 0 || n > 65535 || corners % 3 != 0 || !(part.bright > 0.0f && part.bright < 1000.0f)) return std::nullopt;
        part.piece = static_cast<RoomPiece>(piece);
        const std::array<std::vector<uint16_t>, 3> at{r.wide(n), r.wide(n), r.wide(n)};
        const std::array<std::vector<uint8_t>, 3> colour{r.narrow(n), r.narrow(n), r.narrow(n)};
        part.indices = r.wide(corners);
        if (r.bad || std::any_of(part.indices.begin(), part.indices.end(), [&](uint16_t i) { return i >= n; })) return std::nullopt;
        part.positions.reserve(n * 3);
        part.light.reserve(n * 4);
        for (uint32_t i = 0; i < n; ++i) {
            for (const auto& column : at) part.positions.push_back(signedOf(column[i]) * reach);
            for (const auto& column : colour) part.light.push_back(static_cast<uint8_t>(column[i] + 128));
            part.light.push_back(255);
        }
        model.push_back(std::move(part));
    }
    if (r.bad) return std::nullopt;
    return model;
}

const std::optional<RoomModel>& arenaModel() {
    static const std::optional<RoomModel> model = readRoomModel(room_files::arena());
    return model;
}

} // namespace snooker::renderer
