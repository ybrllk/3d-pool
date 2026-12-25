#pragma once

#include "app/renderer/pbr_shader.hpp"
#include "core/table_geometry.hpp"

#include <raylib.h>

#include <cstdint>
#include <vector>

namespace snooker::renderer {

// Cabinet styles over the same playing surface and pocket geometry.
//   ClassicGold:   JOY Q8 gold legs, espresso apron, cream leather pocket rims, woven nets.
//   XFrameRed: red lacquer rails, chrome pocket castings, open wire ball baskets, X-frame base
//              (a common Chinese 8-ball club cabinet; unbranded).
enum class TableStyle : uint8_t { ClassicGold = 0, XFrameRed = 1 };

// JOY Q8 Gold-Leg table built procedurally from the physics TableGeometry: the cushion nose,
// knuckles, throats and pocket liners follow the exact collision contour. ~10 static draw calls.
class TableMesh {
public:
    // quality 0..3 (Low..Ultra) controls tessellation.
    void init(const TableGeometry& geom, PbrShader& shader, int quality, TableStyle style = TableStyle::ClassicGold);
    TableStyle style() const { return style_; }
    // Rail top albedo (linear rgb) and gold inlay strength for the cloth shader.
    Vector4 railTopShade() const;
    // Chrome pocket castings drawn on the rail top: corner reach, waist half-length (0 = none).
    Vector4 railCaps() const;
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
    TableStyle style_ = TableStyle::ClassicGold;

    void addBatch(Mesh mesh, ShadingModel model, Texture2D tex, float clearcoat, const PbrShader& shader);
};

// Splits a simple polygon (any winding) into triangles. Returns index triples.
std::vector<int> triangulatePolygon(const std::vector<Vector2>& poly);

} // namespace snooker::renderer
