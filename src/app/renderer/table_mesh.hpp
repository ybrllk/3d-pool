#pragma once

#include "app/app_settings.hpp"
#include "app/renderer/club_shader.hpp"
#include "core/table_geometry.hpp"

#include <raylib.h>

namespace snooker::renderer {

// Procedural WPBSA 12ft Snooker Table using ClubLitShader:
// - High-res Strachan green baize with baked pendant light falloff, crisp baulk/"D"/spots, & dark pocket mouths
// - 3D-lit beveled baize cushions & curved WPBSA pocket knuckles
// - High-contrast black leather pocket liners + gleaming antique brass rail caps + varnished mahogany rails & 8 legs
class TableMesh {
public:
    void init(const TableGeometry& geom, const ClubLitShader& litShader);
    void shutdown();
    void draw(const TableGeometry& geom, const ClubLitShader& litShader,
              bool highlightDZone, const app::AppSettings& settings) const;

private:
    Texture2D baizeTexture_{};
    Model clothPlane_{};
    Model unitCube_{};
    Model unitCyl_{};
    bool initialized_ = false;

    void generateBaizeTexture(const TableGeometry& geom);
    void drawLitBox(const ClubLitShader& lit, Vector3 center, Vector3 size,
                    Color color, float roughness, float metallic, int matType) const;
    void drawLitCyl(const ClubLitShader& lit, Vector3 bottomCenter, float radius, float height,
                    Color color, float roughness, float metallic, int matType) const;
};

} // namespace snooker::renderer
