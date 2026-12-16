#include "app/renderer/club_scene.hpp"

#include <raymath.h>

namespace snooker::renderer {

void ClubScene::init(const TableGeometry& geom, const ClubLitShader& litShader) {
    if (initialized_) return;
    halfW_ = geom.spec().halfWidth();
    halfL_ = geom.spec().halfLength();

    unitCube_ = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));
    unitCube_.materials[0].shader = litShader.shader();

    unitCyl_ = LoadModelFromMesh(GenMeshCylinder(1.0f, 1.0f, 18));
    unitCyl_.materials[0].shader = litShader.shader();
    initialized_ = true;
}

void ClubScene::shutdown() {
    if (!initialized_) return;
    UnloadModel(unitCube_);
    UnloadModel(unitCyl_);
    initialized_ = false;
}

void ClubScene::drawLitBox(const ClubLitShader& lit, Vector3 center, Vector3 size,
                           Color color, float roughness, float metallic, int matType) const {
    lit.setMaterial(color, roughness, metallic, matType);
    Matrix mat = MatrixMultiply(MatrixScale(size.x, size.y, size.z),
                                MatrixTranslate(center.x, center.y, center.z));
    Model m = unitCube_;
    m.transform = mat;
    DrawModel(m, {0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
}

void ClubScene::drawLitCyl(const ClubLitShader& lit, Vector3 bottomCenter, float radius, float height,
                           Color color, float roughness, float metallic, int matType) const {
    lit.setMaterial(color, roughness, metallic, matType);
    Matrix mat = MatrixMultiply(MatrixScale(radius, height, radius),
                                MatrixTranslate(bottomCenter.x, bottomCenter.y, bottomCenter.z));
    Model m = unitCyl_;
    m.transform = mat;
    DrawModel(m, {0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
}

void ClubScene::draw(const ClubLitShader& litShader, const app::AppSettings& settings,
                     bool hideOverheadFixtures) const {
    if (!initialized_) return;

    const float floorY = -0.86f;
    const float roomW = 7.8f;
    const float roomL = 9.6f;
    const float wallH = 3.25f;

    // Rich burgundy-charcoal woven snooker hall carpet (lit softly by overhead pendant pool)
    drawLitBox(litShader, {0.0f, floorY - 0.05f, 0.0f}, {roomW, 0.10f, roomL}, Color{62, 30, 26, 255}, 0.92f, 0.0f, 0);

    if (settings.quality != app::GraphicsQuality::Low) {
        const Color wainscot{86, 46, 26, 255};
        const Color upperWall{52, 34, 26, 255};
        const Color brassRail{210, 170, 76, 255};
        const Color darkTrim{42, 22, 13, 255};

        const float wainscotH = 1.25f;
        const float upperH = wallH - wainscotH;
        const float wCenterY = floorY + wainscotH * 0.5f;
        const float uCenterY = floorY + wainscotH + upperH * 0.5f;

        // North (-Z) and South (+Z) wood-paneled club walls
        for (float sign : {-1.0f, 1.0f}) {
            float z = sign * (roomL * 0.5f);
            drawLitBox(litShader, {0.0f, wCenterY, z}, {roomW, wainscotH, 0.12f}, wainscot, 0.45f, 0.04f, 2);
            drawLitBox(litShader, {0.0f, uCenterY, z}, {roomW, upperH, 0.12f}, upperWall, 0.88f, 0.0f, 0);
            drawLitBox(litShader, {0.0f, floorY + wainscotH, z - sign * 0.07f}, {roomW, 0.045f, 0.04f}, brassRail, 0.25f, 0.85f, 3);
            drawLitBox(litShader, {0.0f, floorY + 0.08f, z - sign * 0.07f}, {roomW, 0.16f, 0.04f}, darkTrim, 0.45f, 0.04f, 2);

            // Vertical mahogany wall pilasters for architectural depth
            for (float px : {-2.6f, -0.9f, +0.9f, +2.6f}) {
                drawLitBox(litShader, {px, wCenterY, z - sign * 0.06f}, {0.14f, wainscotH, 0.05f}, darkTrim, 0.42f, 0.04f, 2);
            }
        }

        // West (-X) and East (+X) wood-paneled walls
        for (float sign : {-1.0f, 1.0f}) {
            float x = sign * (roomW * 0.5f);
            drawLitBox(litShader, {x, wCenterY, 0.0f}, {0.12f, wainscotH, roomL}, wainscot, 0.45f, 0.04f, 2);
            drawLitBox(litShader, {x, uCenterY, 0.0f}, {0.12f, upperH, roomL}, upperWall, 0.88f, 0.0f, 0);
            drawLitBox(litShader, {x - sign * 0.07f, floorY + wainscotH, 0.0f}, {0.04f, 0.045f, roomL}, brassRail, 0.25f, 0.85f, 3);
            drawLitBox(litShader, {x - sign * 0.07f, floorY + 0.08f, 0.0f}, {0.04f, 0.16f, roomL}, darkTrim, 0.45f, 0.04f, 2);

            for (float pz : {-3.0f, -1.0f, +1.0f, +3.0f}) {
                drawLitBox(litShader, {x - sign * 0.06f, wCenterY, pz}, {0.05f, wainscotH, 0.14f}, darkTrim, 0.42f, 0.04f, 2);
            }
        }

        if (!hideOverheadFixtures) {
            drawLitBox(litShader, {0.0f, floorY + wallH, 0.0f}, {roomW, 0.10f, roomL}, Color{30, 19, 14, 255}, 0.90f, 0.0f, 0);
        }

        // Traditional wooden scoreboard & cue rack on the East wall (+X)
        const float rackX = roomW * 0.5f - 0.10f;
        drawLitBox(litShader, {rackX, floorY + 1.58f, -0.35f}, {0.06f, 0.72f, 1.25f}, darkTrim, 0.40f, 0.05f, 2);
        drawLitBox(litShader, {rackX - 0.035f, floorY + 1.58f, -0.35f}, {0.01f, 0.62f, 1.15f}, Color{20, 26, 20, 255}, 0.90f, 0.0f, 0);
        for (int i = 0; i < 4; ++i) {
            float cz = 1.05f + i * 0.22f;
            drawLitCyl(litShader, {rackX - 0.06f, floorY + 0.40f, cz}, 0.011f, 1.45f, Color{220, 188, 134, 255}, 0.35f, 0.05f, 4);
        }
    }

    if (!hideOverheadFixtures) {
        const float canopyY = 1.24f;
        const Color brassRod{212, 172, 76, 255};
        const Color lampShadeGreen{22, 96, 50, 255};
        const Color warmBulbGlow{255, 244, 212, 255};

        drawLitBox(litShader, {0.0f, canopyY + 0.18f, 0.0f}, {0.045f, 0.045f, 2.55f}, brassRod, 0.22f, 0.88f, 3);
        for (float rz : {-0.95f, +0.95f}) {
            drawLitCyl(litShader, {0.0f, canopyY + 0.18f, rz}, 0.014f, 1.05f, brassRod, 0.22f, 0.88f, 3);
        }

        for (float lz : {-0.96f, 0.0f, +0.96f}) {
            DrawCylinder({0.0f, canopyY, lz}, 0.09f, 0.24f, 0.18f, 18, lampShadeGreen);
            drawLitCyl(litShader, {0.0f, canopyY - 0.008f, lz}, 0.245f, 0.014f, brassRod, 0.22f, 0.88f, 3);
            // Emissive warm bulb (drawn unlit so it actually glows!)
            DrawSphere({0.0f, canopyY + 0.02f, lz}, 0.062f, warmBulbGlow);
        }
    }

    (void)halfW_;
    (void)halfL_;
}

} // namespace snooker::renderer
