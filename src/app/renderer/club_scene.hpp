#pragma once

#include "app/renderer/pbr_shader.hpp"

#include <raylib.h>

namespace snooker::renderer {

// Dimmed modern tournament arena: dark floor, charcoal walls and a suspended rectangular LED
// canopy whose emissive panel matches the area light used by the shader.
class ClubScene {
public:
    void init(PbrShader& shader, const SceneLighting& light, float floorY, int quality);
    void shutdown();
    // hideCanopy: top-down views look through the canopy.
    void draw(PbrShader& shader, const SceneLighting& light, bool hideCanopy) const;

private:
    struct Batch {
        Mesh mesh{};
        Material material{};
        bool loaded = false;
    };
    Batch room_, canopyFrame_, canopyPanel_;
};

} // namespace snooker::renderer
