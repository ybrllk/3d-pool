#include "app/renderer/club_scene.hpp"

#include <cmath>

namespace snooker::renderer {

void ClubScene::init(const TableGeometry& geom) {
    halfW_ = geom.spec().halfWidth();
    halfL_ = geom.spec().halfLength();
    initialized_ = true;
}

void ClubScene::shutdown() {
    initialized_ = false;
}

void ClubScene::draw(const app::AppSettings& settings) const {
    if (!initialized_) return;

    // Room floor sits 0.85 m below the playing slate surface (WPBSA table height = 851..876 mm)
    const float floorY = -0.86f;
    const float roomW = 7.4f;
    const float roomL = 9.2f;
    const float wallH = 3.25f;

    // Warm dark burgundy/charcoal club carpet floor
    DrawCube({0.0f, floorY - 0.05f, 0.0f}, roomW, 0.10f, roomL, Color{34, 20, 18, 255});

    // Subtle warm spotlight pool on the floor underneath the table
    DrawCylinder({0.0f, floorY + 0.002f, 0.0f}, 2.4f, 2.4f, 0.003f, 24, Color{46, 28, 22, 255});

    if (settings.quality != app::GraphicsQuality::Low) {
        // Warm mahogany wood-paneled club walls (wainscoting + darker upper plaster)
        const Color wainscot{52, 29, 17, 255};
        const Color upperWall{38, 24, 18, 255};
        const Color brassRail{178, 140, 62, 255};
        const Color darkTrim{30, 16, 10, 255};

        const float wainscotH = 1.25f;
        const float upperH = wallH - wainscotH;
        const float wCenterY = floorY + wainscotH * 0.5f;
        const float uCenterY = floorY + wainscotH + upperH * 0.5f;

        // North (-Z) and South (+Z) walls
        for (float sign : {-1.0f, 1.0f}) {
            float z = sign * (roomL * 0.5f);
            DrawCube({0.0f, wCenterY, z}, roomW, wainscotH, 0.12f, wainscot);
            DrawCube({0.0f, uCenterY, z}, roomW, upperH, 0.12f, upperWall);
            // Brass chair rail molding
            DrawCube({0.0f, floorY + wainscotH, z - sign * 0.07f}, roomW, 0.045f, 0.04f, brassRail);
            // Baseboard
            DrawCube({0.0f, floorY + 0.08f, z - sign * 0.07f}, roomW, 0.16f, 0.04f, darkTrim);
        }

        // West (-X) and East (+X) walls
        for (float sign : {-1.0f, 1.0f}) {
            float x = sign * (roomW * 0.5f);
            DrawCube({x, wCenterY, 0.0f}, 0.12f, wainscotH, roomL, wainscot);
            DrawCube({x, uCenterY, 0.0f}, 0.12f, upperH, roomL, upperWall);
            DrawCube({x - sign * 0.07f, floorY + wainscotH, 0.0f}, 0.04f, 0.045f, roomL, brassRail);
            DrawCube({x - sign * 0.07f, floorY + 0.08f, 0.0f}, 0.04f, 0.16f, roomL, darkTrim);
        }

        // Ceiling
        DrawCube({0.0f, floorY + wallH, 0.0f}, roomW, 0.10f, roomL, Color{24, 15, 11, 255});

        // Traditional Club Wall Scoreboard & Cue Rack on the East wall (+X)
        const float rackX = roomW * 0.5f - 0.10f;
        DrawCube({rackX, floorY + 1.55f, -0.35f}, 0.06f, 0.72f, 1.25f, Color{42, 22, 12, 255});
        DrawCube({rackX - 0.035f, floorY + 1.55f, -0.35f}, 0.01f, 0.62f, 1.15f, Color{18, 22, 18, 255});
        // Brass wall rack accents
        for (int i = 0; i < 4; ++i) {
            float cz = 1.05f + i * 0.22f;
            DrawCylinder({rackX - 0.06f, floorY + 0.40f, cz}, 0.008f, 0.014f, 1.45f, 8, Color{208, 174, 120, 255});
        }
    }

    // Classic overhead Snooker Club pendant lamp canopy (3 green-enamel & brass shades)
    const float canopyY = 1.18f;
    const Color brassRod{192, 154, 70, 255};
    const Color lampShadeGreen{20, 78, 42, 255};
    const Color warmBulbGlow{255, 240, 200, 255};

    // Horizontal brass suspension bar + ceiling rods
    DrawCube({0.0f, canopyY + 0.18f, 0.0f}, 0.045f, 0.045f, 2.55f, brassRod);
    for (float rz : {-0.95f, +0.95f}) {
        DrawCylinder({0.0f, canopyY + 0.20f, rz}, 0.014f, 0.014f, 1.05f, 8, brassRod);
    }

    // Three classic conical snooker lamps centered along the 12ft length
    for (float lz : {-0.96f, 0.0f, +0.96f}) {
        DrawCylinder({0.0f, canopyY, lz}, 0.09f, 0.24f, 0.18f, 16, lampShadeGreen);
        DrawCylinder({0.0f, canopyY - 0.005f, lz}, 0.245f, 0.245f, 0.014f, 16, brassRod);
        DrawSphere({0.0f, canopyY + 0.02f, lz}, 0.065f, warmBulbGlow);
    }

    (void)halfW_;
    (void)halfL_;
}

} // namespace snooker::renderer
