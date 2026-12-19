#include "app/renderer/club_scene.hpp"

#include "app/renderer/mesh_builder.hpp"

#include <raymath.h>
#include <rlgl.h>

namespace snooker::renderer {

namespace {

void makeBatch(MeshBuilder& mb, Shader& shader, Mesh& mesh, Material& mat, bool& loaded) {
    mesh = mb.upload();
    mat = LoadMaterialDefault();
    mat.shader = shader;
    loaded = mesh.vertexCount > 0;
}

void freeBatch(Mesh& mesh, Material& mat, bool& loaded) {
    if (!loaded) return;
    UnloadMesh(mesh);
    mat.shader = Shader{};
    RL_FREE(mat.maps);
    loaded = false;
}

} // namespace

void ClubScene::init(PbrShader& shader, const SceneLighting& light, float floorY, int quality) {
    shutdown();
    const Surface floorWood{{44, 31, 23, 255}, 0.42f, 0.0f};
    const Surface carpet{{30, 33, 42, 255}, 0.95f, 0.0f};
    const Surface wall{{24, 24, 28, 255}, 0.92f, 0.0f};
    const Surface wallPanel{{34, 33, 38, 255}, 0.75f, 0.0f};
    const Surface ceiling{{10, 10, 12, 255}, 0.95f, 0.0f};
    // Satin graphite powder-coat: reads as a lit fixture from above instead of a black slab
    const Surface metal{{56, 56, 60, 255}, 0.55f, 0.0f};
    const Surface trimGold{{196, 158, 82, 255}, 0.32f, 1.0f};
    const Surface chrome{{170, 170, 176, 255}, 0.2f, 1.0f};

    const float W = 7.5f, L = 9.0f, H = 4.6f; // Half width, half length, height of the room
    const float y0 = floorY, y1 = floorY + H;

    MeshBuilder room;
    // Floor planks: strips with slight tone variation
    const int planks = quality >= 2 ? 60 : 20;
    for (int i = 0; i < planks; ++i) {
        const float x0 = -W + 2.0f * W * i / planks, x1 = -W + 2.0f * W * (i + 1) / planks;
        Surface s = floorWood;
        const int v = (i * 37) % 9 - 4;
        s.albedo.r = static_cast<unsigned char>(s.albedo.r + v);
        s.albedo.g = static_cast<unsigned char>(s.albedo.g + v);
        room.quad({x0, y0, -L}, {x0, y0, L}, {x1, y0, L}, {x1, y0, -L}, s);
    }
    // Tournament carpet under the table
    room.quad({-2.2f, y0 + 0.003f, -3.0f}, {-2.2f, y0 + 0.003f, 3.0f}, {2.2f, y0 + 0.003f, 3.0f}, {2.2f, y0 + 0.003f, -3.0f}, carpet);
    // Walls with recessed panels and a ceiling
    room.quad({-W, y0, -L}, {W, y0, -L}, {W, y1, -L}, {-W, y1, -L}, wall);
    room.quad({W, y0, L}, {-W, y0, L}, {-W, y1, L}, {W, y1, L}, wall);
    room.quad({-W, y0, L}, {-W, y0, -L}, {-W, y1, -L}, {-W, y1, L}, wall);
    room.quad({W, y0, -L}, {W, y0, L}, {W, y1, L}, {W, y1, -L}, wall);
    room.quad({-W, y1, -L}, {-W, y1, L}, {W, y1, L}, {W, y1, -L}, ceiling);
    for (int i = -3; i <= 3; ++i) {
        const float c = i * 2.0f, hw = 0.85f;
        room.quad({c - hw, y0 + 0.9f, -L + 0.02f}, {c + hw, y0 + 0.9f, -L + 0.02f}, {c + hw, y0 + 3.4f, -L + 0.02f}, {c - hw, y0 + 3.4f, -L + 0.02f}, wallPanel);
        room.quad({c + hw, y0 + 0.9f, L - 0.02f}, {c - hw, y0 + 0.9f, L - 0.02f}, {c - hw, y0 + 3.4f, L - 0.02f}, {c + hw, y0 + 3.4f, L - 0.02f}, wallPanel);
    }
    for (int i = -4; i <= 4; ++i) {
        const float c = i * 1.9f, hw = 0.8f;
        room.quad({-W + 0.02f, y0 + 0.9f, c + hw}, {-W + 0.02f, y0 + 0.9f, c - hw}, {-W + 0.02f, y0 + 3.4f, c - hw}, {-W + 0.02f, y0 + 3.4f, c + hw}, wallPanel);
        room.quad({W - 0.02f, y0 + 0.9f, c - hw}, {W - 0.02f, y0 + 0.9f, c + hw}, {W - 0.02f, y0 + 3.4f, c + hw}, {W - 0.02f, y0 + 3.4f, c - hw}, wallPanel);
    }
    makeBatch(room, shader.shader(), room_.mesh, room_.material, room_.loaded);

    // Canopy frame (black anodised) with lamp dividers and suspension rods
    const Vector3 c = light.canopyCenter;
    const float hx = light.canopyHalf.x, hz = light.canopyHalf.y;
    MeshBuilder frame;
    const float rim = 0.05f, depth = 0.10f;
    frame.box({c.x, c.y + depth * 0.5f + 0.004f, c.z}, {hx + rim, depth * 0.5f, hz + rim}, metal);
    // Brushed-gold band around the canopy's lower edge, matching the table's gold accents
    const float bandY = c.y + 0.012f, bandH = 0.008f;
    frame.box({c.x, bandY, c.z - hz - rim - 0.002f}, {hx + rim + 0.002f, bandH, 0.002f}, trimGold);
    frame.box({c.x, bandY, c.z + hz + rim + 0.002f}, {hx + rim + 0.002f, bandH, 0.002f}, trimGold);
    frame.box({c.x - hx - rim - 0.002f, bandY, c.z}, {0.002f, bandH, hz + rim + 0.002f}, trimGold);
    frame.box({c.x + hx + rim + 0.002f, bandY, c.z}, {0.002f, bandH, hz + rim + 0.002f}, trimGold);
    const float barY = c.y - 0.006f;
    for (int i = 1; i < 4; ++i) {
        const float x = c.x - hx + 2.0f * hx * i / 4.0f;
        frame.box({x, barY, c.z}, {0.012f, 0.006f, hz}, metal);
    }
    frame.box({c.x, barY, c.z}, {hx, 0.006f, 0.012f}, metal);
    frame.box({c.x, barY, c.z - hz}, {hx + rim, 0.008f, 0.010f}, metal);
    frame.box({c.x, barY, c.z + hz}, {hx + rim, 0.008f, 0.010f}, metal);
    frame.box({c.x - hx, barY, c.z}, {0.010f, 0.008f, hz + rim}, metal);
    frame.box({c.x + hx, barY, c.z}, {0.010f, 0.008f, hz + rim}, metal);
    for (int sx = -1; sx <= 1; sx += 2) {
        for (int sz = -1; sz <= 1; sz += 2) {
            const float rx = c.x + sx * (hx - 0.1f), rz = c.z + sz * (hz - 0.05f);
            const float ry0 = c.y + depth, ry1 = y1;
            frame.box({rx, 0.5f * (ry0 + ry1), rz}, {0.004f, 0.5f * (ry1 - ry0), 0.004f}, chrome);
        }
    }
    makeBatch(frame, shader.shader(), canopyFrame_.mesh, canopyFrame_.material, canopyFrame_.loaded);

    MeshBuilder panel;
    const Surface white{{255, 255, 255, 255}, 0.5f, 0.0f};
    panel.quad({c.x - hx, c.y, c.z - hz}, {c.x + hx, c.y, c.z - hz}, {c.x + hx, c.y, c.z + hz}, {c.x - hx, c.y, c.z + hz}, white);
    makeBatch(panel, shader.shader(), canopyPanel_.mesh, canopyPanel_.material, canopyPanel_.loaded);
}

void ClubScene::shutdown() {
    freeBatch(room_.mesh, room_.material, room_.loaded);
    freeBatch(canopyFrame_.mesh, canopyFrame_.material, canopyFrame_.loaded);
    freeBatch(canopyPanel_.mesh, canopyPanel_.material, canopyPanel_.loaded);
}

void ClubScene::draw(PbrShader& shader, const SceneLighting& light, bool hideCanopy) const {
    rlDisableBackfaceCulling();
    shader.setSurfaceOverride(false);
    shader.setClearcoat(0.0f);
    shader.setModel(ShadingModel::Standard);
    if (room_.loaded) DrawMesh(room_.mesh, room_.material, MatrixIdentity());
    if (!hideCanopy) {
        if (canopyFrame_.loaded) DrawMesh(canopyFrame_.mesh, canopyFrame_.material, MatrixIdentity());
        shader.setModel(ShadingModel::Emissive);
        shader.setEmissive(light.canopyRadiance);
        if (canopyPanel_.loaded) DrawMesh(canopyPanel_.mesh, canopyPanel_.material, MatrixIdentity());
        shader.setModel(ShadingModel::Standard);
    }
    rlEnableBackfaceCulling();
}

} // namespace snooker::renderer
