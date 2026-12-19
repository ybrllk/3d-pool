#pragma once

#include "app/renderer/pbr_shader.hpp"
#include "core/table_geometry.hpp"

#include <raylib.h>

#include <vector>

namespace snooker::renderer {

// JOY Q8 Gold-Leg table built procedurally from the physics TableGeometry: the cushion nose,
// knuckles, throats and pocket liners follow the exact collision contour. ~10 static draw calls.
class TableMesh {
public:
    // quality 0..3 (Low..Ultra) controls tessellation.
    void init(const TableGeometry& geom, PbrShader& shader, int quality);
    void shutdown();
    void draw(PbrShader& shader) const;

    // 2D contour (x, z) of the cushion nose / pocket liners, counter-clockwise. Exposed for tests
    // and debugging overlays.
    const std::vector<Vector2>& contour() const { return contour_; }

    // Height of the rail top (metres above the slate).
    float railTopY() const { return railTopY_; }
    float floorY() const { return floorY_; }

private:
    struct Batch {
        Mesh mesh{};
        Material material{};
        ShadingModel model = ShadingModel::Standard;
        float clearcoat = 0.0f;
        bool loaded = false;
    };

    std::vector<Vector2> contour_;
    std::vector<bool> contourIsLiner_;
    std::vector<Batch> batches_;
    std::vector<Texture2D> textures_;
    float railTopY_ = 0.05f;
    float floorY_ = -0.80f;

    void addBatch(Mesh mesh, ShadingModel model, Texture2D tex, float clearcoat, Shader& shader);
};

// Splits a simple polygon (any winding) into triangles. Returns index triples.
std::vector<int> triangulatePolygon(const std::vector<Vector2>& poly);

} // namespace snooker::renderer
