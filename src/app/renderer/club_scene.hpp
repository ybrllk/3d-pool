#pragma once

#include "app/app_settings.hpp"
#include "core/table_geometry.hpp"

#include <raylib.h>

namespace snooker::renderer {

// Classic Snooker Club room: warm mahogany wood paneling, wainscot trim, brass pendant canopy lamps
class ClubScene {
public:
    void init(const TableGeometry& geom);
    void shutdown();
    void draw(const app::AppSettings& settings, bool hideOverheadFixtures = false) const;

private:
    bool initialized_ = false;
    double halfW_ = 0.889;
    double halfL_ = 1.7845;
};

} // namespace snooker::renderer
