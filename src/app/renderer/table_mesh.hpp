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
//   American:    black satin rails with metal round them and round corners, a black body on four leaning legs, closed pockets.
//   FullSize:    the snooker table: dark red rails with round corners, a gold band and eight fluted legs, leather pockets, no sights.
enum class TableStyle : uint8_t { ClassicGold = 0, XFrameRed = 1, American = 2, FullSize = 3 };
// American and full-size snooker tables have one cabinet; `chinese` is the one for the others.
TableStyle cabinetFor(TableKind kind, TableStyle chinese);

// JOY Q8 Gold-Leg table built procedurally from the physics TableGeometry: the cushion nose,
// knuckles, throats and pocket liners follow the exact collision contour. ~10 static draw calls.
class TableMesh {
public:
    // quality 0..3 (Low..Ultra) controls tessellation.
    void init(const TableGeometry& geom, PbrShader& shader, int quality, TableStyle style = TableStyle::ClassicGold);
    TableStyle style() const { return style_; }
    // Rail top albedo (linear rgb) and gold inlay strength for the cloth shader.
    Vector4 railTopShade() const;
    // Metal pocket castings drawn on the rail top: corner reach, waist half-length (0 = none), z = how dark they are;
    // w = radius of the round corners (0 = square).
    Vector4 railCaps() const;
    void shutdown();
    void draw(PbrShader& shader, float eyeY) const; // Seen from this height
    void drawNets(PbrShader& shader) const; // After all else: one sees through them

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
        float grain = 0.0f;     // Of wood: how deep the pattern of its picture is cut (m)
        bool loaded = false;
        bool underside = false; // Only seen from below it: from above it would be a whole hidden layer under the cloth
    };

    std::vector<Vector2> contour_;
    std::vector<bool> contourIsLiner_;
    std::vector<Batch> batches_;
    std::vector<Texture2D> textures_;
    float railTopY_ = 0.05f;
    float floorY_ = -0.80f;
    float undersideY_ = 0.0f;
    TableStyle style_ = TableStyle::ClassicGold;

    void draw(const Batch& batch, PbrShader& shader) const;
    void addBatch(Mesh mesh, ShadingModel model, Texture2D tex, float clearcoat, const PbrShader& shader);
};

// Splits a simple polygon (any winding) into triangles. Returns index triples.
std::vector<int> triangulatePolygon(const std::vector<Vector2>& poly);

} // namespace snooker::renderer
