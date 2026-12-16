#pragma once

#include "app/app_settings.hpp"
#include "app/renderer/club_shader.hpp"
#include "core/table_geometry.hpp"

#include <raylib.h>

namespace snooker::renderer {

// Classic Snooker Club room rendered with ClubLitShader:
// warm mahogany wainscoting, brass wall trim, club carpet, wall cue rack, and triple green-enamel pendant canopy.
class ClubScene {
public:
    void init(const TableGeometry& geom, const ClubLitShader& litShader);
    void shutdown();
    void draw(const ClubLitShader& litShader, const app::AppSettings& settings,
              bool hideOverheadFixtures = false) const;

private:
    Model unitCube_{};
    Model unitCyl_{};
    bool initialized_ = false;
    double halfW_ = 0.889;
    double halfL_ = 1.7845;

    void drawLitBox(const ClubLitShader& lit, Vector3 center, Vector3 size,
                    Color color, float roughness, float metallic, int matType) const;
    void drawLitCyl(const ClubLitShader& lit, Vector3 bottomCenter, float radius, float height,
                    Color color, float roughness, float metallic, int matType) const;
};

} // namespace snooker::renderer
