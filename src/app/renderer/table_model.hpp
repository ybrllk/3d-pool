#pragma once

// The Chinese, snooker and American tables, modelled in Blender (tools/table-model) for each size of their pockets, with
// the light on them worked out beforehand. Free of Raylib.

#include "core/types.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace snooker::renderer {

// What a piece is made of. The numbers stand in the files: new ones go before Count
enum class TablePiece : uint8_t {
    Cloth, RailWood, Leather, Silver, Gold, GoldSatin, Panel, BlackLacquer, PocketLining, Thread, Pearl, Underside, // Chinese
    Mahogany, TanLeather, GoldPaint, DarkMould, Iron, Brass,                                                        // Snooker
    Charcoal, Aluminium, Rubber, BlackSatin,                                                                        // American
    Maple,                                                                                                          // Snooker: the long rest
    Count
};

struct TableModelPart {
    TablePiece piece = TablePiece::Cloth;
    std::vector<float> positions; // x, y, z: metres, y = 0 on the slate
    std::vector<float> normals;
    std::vector<float> uvs;
    // For each point: how open it is to the room, how much of the lamp it sees, how much lit cloth it sees; the last is 255
    std::vector<uint8_t> light;
    std::vector<uint16_t> indices;
};

struct TableModel {
    float cornerMouth = 0.0f, middleMouth = 0.0f; // The pockets it was made for (m)
    std::vector<TableModelPart> parts; // Each piece in halves or quarters of the table, so that those out of view can be left out
};

// Low keeps the simple table drawn from the geometry; every other quality shows the model in full.
constexpr bool showsTableModel(int level) { return level > 0; }

// Reads a model written by tools/table-model/export.py. Nothing if it is broken.
std::optional<TableModel> readTableModel(std::span<const uint8_t> file);
// The model that fits this table exactly, or nothing.
std::optional<TableModel> tableModelFor(const TableSpec& spec);

} // namespace snooker::renderer
