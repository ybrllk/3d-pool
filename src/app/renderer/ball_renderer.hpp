#pragma once

#include "app/renderer/ball_detail.hpp"
#include "app/renderer/pbr_shader.hpp"
#include "core/types.hpp"

#include <raylib.h>

#include <array>
#include <vector>

namespace snooker::renderer {

// Clearcoat phenolic balls: numbered pool set, Pro-Cup 6-dot cue ball and snooker colours.
class BallRenderer {
public:
    void init(PbrShader& shader, int quality);
    void shutdown();

    // Draws every visible ball (on the slate or still dropping into a pocket), on a picture that is `height` pixels high.
    void draw(PbrShader& shader, const TableState& table, double radius, const Camera3D& cam, float height) const;

    // Sphere occluders (x, y, z, r) for contact shadows on the cloth.
    static int collectOccluders(const TableState& table, double radius, Vector4* out, int maxCount);
    static int collectColors(const TableState& table, Vector3* out, int maxCount); // Of the same balls, linear

    Texture2D textureFor(const BallState& b) const;

private:
    std::array<Mesh, kBallRings.size()> spheres_{}; // Up to finest_
    int finest_ = 0;
    Material material_{};
    bool loaded_ = false;
    Texture2D cue_{};
    std::array<Texture2D, 16> pool_{};    // index = number (1..15)
    std::array<Texture2D, 8> snooker_{};  // index = BallColor
};

// Unit sphere with u = atan2(z, x)/2pi + 0.5, v = acos(y)/pi (matches proctex mapping).
Mesh genBallSphere(int rings, int slices);

} // namespace snooker::renderer
