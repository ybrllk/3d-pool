#pragma once

#include "app/app_settings.hpp"
#include "core/table_geometry.hpp"

#include <raylib.h>

namespace snooker::renderer {

// Procedural WPBSA 12ft Snooker Table: Strachan baize with baked pendant light falloff,
// crisp baulk line & "D", exact straight/curved cushion knuckles, mahogany rails & brass plates.
class TableMesh {
public:
    void init(const TableGeometry& geom);
    void shutdown();
    void draw(const TableGeometry& geom, bool highlightDZone, const app::AppSettings& settings) const;

private:
    Texture2D baizeTexture_{};
    Model clothPlane_{};
    bool initialized_ = false;

    void generateBaizeTexture(const TableGeometry& geom);
};

} // namespace snooker::renderer
