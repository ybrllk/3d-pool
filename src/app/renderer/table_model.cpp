#include "app/renderer/table_model.hpp"

#include "app/inflate.hpp"
#include "app/renderer/table_model_data.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace snooker::renderer {
namespace {

// The file: "BTM2", its size once unpacked, corner and middle mouth (m), reach (m); then packed: number of parts, and for each its
// piece, its mirrors (1: across x = 0, 2: across z = 0), 2 spare bytes, points, lowest u and v, how far they reach,
// indices; then columns, each number as the step from the one before and 16-bit ones split into low and high bytes:
// x, y, z (the reach = 32767), normal (folded octahedron), u, v, open, lamp, cloth, indices.
struct Reader {
    std::span<const uint8_t> in;
    std::size_t at = 0;
    bool bad = false;

    template <class T> T one() {
        T v{};
        if (at + sizeof(T) > in.size()) {
            bad = true;
            return v;
        }
        std::memcpy(&v, in.data() + at, sizeof(T));
        at += sizeof(T);
        return v;
    }
    // A column of n numbers
    std::vector<uint16_t> wide(std::size_t n) {
        std::vector<uint16_t> out;
        if (bad || in.size() - at < n * 2) {
            bad = true;
            return out;
        }
        out.resize(n);
        uint16_t last = 0;
        for (std::size_t i = 0; i < n; ++i) out[i] = last = static_cast<uint16_t>(last + in[at + i] + 256 * in[at + n + i]);
        at += n * 2;
        return out;
    }
    std::vector<uint8_t> narrow(std::size_t n) {
        std::vector<uint8_t> out;
        if (bad || in.size() - at < n) {
            bad = true;
            return out;
        }
        out.resize(n);
        uint8_t last = 0;
        for (std::size_t i = 0; i < n; ++i) out[i] = last = static_cast<uint8_t>(last + in[at + i]);
        at += n;
        return out;
    }
};

constexpr std::size_t kHead = 20;
struct Head {
    uint32_t size = 0;
    float corner = 0.0f, middle = 0.0f, reach = 0.0f;
};
std::optional<Head> readHead(std::span<const uint8_t> file) {
    Reader r{file};
    const bool ours = r.one<std::array<char, 4>>() == std::array<char, 4>{'B', 'T', 'M', '2'};
    Head h;
    h.size = r.one<uint32_t>();
    h.corner = r.one<float>();
    h.middle = r.one<float>();
    h.reach = r.one<float>();
    if (r.bad || !ours || h.size > 16u << 20 || !(h.reach > 0.0f && h.reach < 10.0f)) return std::nullopt;
    return h;
}

float signedOf(uint16_t v) { return static_cast<float>(static_cast<int16_t>(v)) / 32767.0f; }

// The same shape on the other side. Seen in a mirror the corners run the other way round.
TableModelPart mirrored(const TableModelPart& part, bool acrossX) {
    TableModelPart out = part;
    for (std::size_t i = acrossX ? 0 : 2; i < out.positions.size(); i += 3) {
        out.positions[i] = -out.positions[i];
        out.normals[i] = -out.normals[i];
    }
    for (std::size_t i = 0; i + 2 < out.indices.size(); i += 3) std::swap(out.indices[i + 1], out.indices[i + 2]);
    return out;
}

} // namespace

std::optional<TableModel> readTableModel(std::span<const uint8_t> file) {
    const auto head = readHead(file);
    if (!head) return std::nullopt;
    const auto raw = inflate(file.subspan(kHead), head->size);
    if (!raw) return std::nullopt;
    Reader r{*raw};
    TableModel model;
    model.cornerMouth = head->corner;
    model.middleMouth = head->middle;
    const uint32_t count = r.one<uint32_t>();
    for (uint32_t p = 0; p < count && !r.bad; ++p) {
        TableModelPart part;
        const uint8_t piece = r.one<uint8_t>(), mirrors = r.one<uint8_t>();
        r.one<uint16_t>();
        const uint32_t n = r.one<uint32_t>();
        const float u0 = r.one<float>(), v0 = r.one<float>(), reach = r.one<float>();
        const uint32_t corners = r.one<uint32_t>();
        if (r.bad || piece >= static_cast<uint8_t>(TablePiece::Count) || n == 0 || n > 65535 || corners % 3 != 0) return std::nullopt;
        part.piece = static_cast<TablePiece>(piece);
        std::array<std::vector<uint16_t>, 7> c;
        for (auto& column : c) column = r.wide(n);
        const auto open = r.narrow(n), lamp = r.narrow(n), cloth = r.narrow(n);
        part.indices = r.wide(corners);
        if (r.bad || std::any_of(part.indices.begin(), part.indices.end(), [&](uint16_t i) { return i >= n; })) return std::nullopt;
        for (uint32_t i = 0; i < n; ++i) {
            for (std::size_t a = 0; a < 3; ++a) part.positions.push_back(signedOf(c[a][i]) * head->reach);
            float x = signedOf(c[3][i]), z = signedOf(c[4][i]);
            const float y = 1.0f - std::abs(x) - std::abs(z);
            if (y < 0.0f) { // Folded over from below
                const float fx = (1.0f - std::abs(z)) * (x < 0.0f ? -1.0f : 1.0f);
                z = (1.0f - std::abs(x)) * (z < 0.0f ? -1.0f : 1.0f);
                x = fx;
            }
            const float len = std::sqrt(x * x + y * y + z * z);
            for (const float v : {x / len, y / len, z / len}) part.normals.push_back(v);
            part.uvs.push_back(u0 + (signedOf(c[5][i]) * 32767.0f + 32768.0f) / 65535.0f * reach);
            part.uvs.push_back(v0 + (signedOf(c[6][i]) * 32767.0f + 32768.0f) / 65535.0f * reach);
            for (const uint8_t v : {open[i], lamp[i], cloth[i]}) part.light.push_back(static_cast<uint8_t>(v + 128));
            part.light.push_back(255);
        }
        const std::size_t first = model.parts.size();
        model.parts.push_back(std::move(part));
        for (const int side : {1, 2}) {
            if (!(mirrors & side)) continue;
            for (std::size_t i = first, have = model.parts.size(); i < have; ++i) model.parts.push_back(mirrored(model.parts[i], side == 1));
        }
    }
    if (r.bad) return std::nullopt;
    return model;
}

std::optional<TableModel> tableModelFor(const TableSpec& spec) {
    using Files = std::array<std::span<const uint8_t>, 3>;
    Files files;
    switch (spec.kind) {
        case TableKind::Chinese: files = {table_files::chinese_pro(), table_files::chinese_club(), table_files::chinese_standard()}; break;
        case TableKind::Snooker:
            if (std::abs(spec.playWidth - TableSpec::wpbsa12ftSnooker().playWidth) > 1e-5) return std::nullopt; // Full size only
            files = {table_files::snooker_pro(), table_files::snooker_club(), table_files::snooker_standard()};
            break;
        case TableKind::American: files = {table_files::american_pro(), table_files::american_club(), table_files::american_standard()}; break;
    }
    for (const auto file : files) {
        const auto head = readHead(file);
        if (head && std::abs(head->corner - spec.cornerMouthWidth) < 1e-5 && std::abs(head->middle - spec.middleMouthWidth) < 1e-5) return readTableModel(file);
    }
    return std::nullopt;
}

} // namespace snooker::renderer
