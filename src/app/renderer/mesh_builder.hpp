#pragma once

#include <algorithm>
#include <raylib.h>

#include <cstdint>
#include <vector>

namespace snooker::renderer {

// Per-vertex surface parameters packed into texcoord2: x = roughness, y = metallic.
struct Surface {
    Color albedo{255, 255, 255, 255}; // sRGB
    float roughness = 0.5f;
    float metallic = 0.0f;
};

// CPU-side accumulator for static, material-batched meshes. Everything that shares a
// shading model goes into one MeshBuilder and is uploaded as a single draw call.
class MeshBuilder {
public:
    void clear();
    bool empty() const { return positions_.empty(); }
    std::size_t vertexCount() const { return positions_.size() / 3; }

    // Fewer corners on everything round from here on: for things that are only seen from afar.
    void setRoundness(float share) { roundness_ = share; }

    // Raw triangle with explicit normals and UVs.
    void triangle(Vector3 a, Vector3 b, Vector3 c, Vector3 na, Vector3 nb, Vector3 nc,
                  Vector2 ua, Vector2 ub, Vector2 uc, const Surface& s);
    // Flat-shaded triangle (normal from winding, counter-clockwise = front).
    void triangleFlat(Vector3 a, Vector3 b, Vector3 c, const Surface& s);
    // Quad a-b-c-d (counter-clockwise), flat shaded, UVs 0..1.
    void quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, const Surface& s);
    // ... with the picture's corner `from` at a and `to` at c.
    void quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector2 from, Vector2 to, const Surface& s);
    // Axis-aligned box centred at c with half extents h, optionally rotated about Y.
    void box(Vector3 c, Vector3 h, const Surface& s, float yawRad = 0.0f);
    // Lathe: profile points (radius, y) revolved about a vertical axis at `center`.
    // smooth=false gives faceted (diamond-cut) shading. angle range in radians.
    void lathe(Vector3 center, const std::vector<Vector2>& profile, int segments, const Surface& s,
               bool smooth = true, float angle0 = 0.0f, float angle1 = 6.28318530718f,
               bool capEnds = false);
    // Tube along a polyline with a circular cross-section.
    void tube(const std::vector<Vector3>& path, float radius, int sides, const Surface& s);

    // Uploads to GPU. The builder keeps its data unless clear() is called.
    Mesh upload() const;

private:
    std::vector<float> positions_;
    std::vector<float> normals_;
    std::vector<float> uvs_;
    std::vector<float> uv2_;
    std::vector<unsigned char> colors_;
    float roundness_ = 1.0f;

    int corners(int asked) const { return std::min(asked, std::max(5, static_cast<int>(static_cast<float>(asked) * roundness_ + 0.5f))); }

    void push(Vector3 p, Vector3 n, Vector2 uv, const Surface& s);
};

} // namespace snooker::renderer
