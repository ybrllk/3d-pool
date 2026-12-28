#pragma once

// Pieces that a table's cabinet is put together from.

#include "app/renderer/mesh_builder.hpp"
#include "app/renderer/rounded_outline.hpp"

#include <vector>

namespace snooker::renderer {

// Rows of points joined into one skin with soft normals. `way`: roughly where its middle looks. `closed`: each row ends
// where it began. `uScale`: pictures of the texture per metre.
void skin(MeshBuilder& mb, const std::vector<std::vector<Vector3>>& rows, const Surface& s, Vector3 way, float uScale = 1.0f, bool closed = false);

// A moulding round the table: `profile` is (how far out, height), from the top down.
void moulding(MeshBuilder& mb, float halfX, float halfZ, float round, int segs, const std::vector<Vector2>& profile, const Surface& s);

} // namespace snooker::renderer
