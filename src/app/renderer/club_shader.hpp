#pragma once

#include <raylib.h>

namespace snooker::renderer {

// Lightweight OpenGL 3.3 3-pendant-lamp Blinn-Phong + procedural surface shader
// Used for mahogany rails, green baize cushions, brass pocket plates, leather liners, cue stick, and club room.
class ClubLitShader {
public:
    void init();
    void shutdown();

    Shader shader() const { return shader_; }

    // Call once per frame with current camera position
    void beginFrame(const Camera3D& camera) const;

    // Sets material properties before drawing a mesh with this shader:
    // materialType: 0 = matte/carpet/wall, 1 = wool baize cushion, 2 = varnished mahogany wood, 3 = polished brass, 4 = ash cue wood
    void setMaterial(Color baseColor, float roughness, float metallic, int materialType) const;

private:
    Shader shader_{};
    int locViewPos_ = -1;
    int locBaseColor_ = -1;
    int locRoughness_ = -1;
    int locMetallic_ = -1;
    int locMatType_ = -1;
    bool initialized_ = false;
};

} // namespace snooker::renderer
