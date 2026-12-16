#include "app/renderer/table_mesh.hpp"

#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace snooker::renderer {

namespace {
constexpr float kPi = 3.1415926535f;

// Simple deterministic hash for subtle Strachan baize wool micro-weave
inline float weaveNoise(int x, int y) {
    uint32_t h = static_cast<uint32_t>(x * 374761393u + y * 668265263u);
    h = (h ^ (h >> 13)) * 1274126177u;
    h = h ^ (h >> 16);
    return static_cast<float>(h & 0xFFu) / 255.0f;
}
} // namespace

void TableMesh::init(const TableGeometry& geom) {
    if (initialized_) return;
    generateBaizeTexture(geom);

    const float w = static_cast<float>(geom.spec().playWidth + 0.16);
    const float l = static_cast<float>(geom.spec().playLength + 0.16);
    Mesh plane = GenMeshPlane(w, l, 1, 1);
    clothPlane_ = LoadModelFromMesh(plane);
    clothPlane_.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = baizeTexture_;
    initialized_ = true;
}

void TableMesh::shutdown() {
    if (!initialized_) return;
    UnloadModel(clothPlane_);
    UnloadTexture(baizeTexture_);
    initialized_ = false;
}

void TableMesh::generateBaizeTexture(const TableGeometry& geom) {
    const int texW = 512;
    const int texH = 1024;
    const double totalW = geom.spec().playWidth + 0.16;
    const double totalL = geom.spec().playLength + 0.16;
    const double hw = geom.spec().halfWidth();
    const double hl = geom.spec().halfLength();
    const double baulkZ = geom.spec().baulkLineZ();
    const double dRad = geom.spec().dRadius;

    std::vector<uint8_t> pixels(static_cast<size_t>(texW) * texH * 4);

    for (int py = 0; py < texH; ++py) {
        // v = 0 maps to -Z (Top/Black end), v = 1 maps to +Z (Baulk end)
        double v = (static_cast<double>(py) + 0.5) / static_cast<double>(texH);
        double wz = (v - 0.5) * totalL;

        for (int px = 0; px < texW; ++px) {
            double u = (static_cast<double>(px) + 0.5) / static_cast<double>(texW);
            double wx = (u - 0.5) * totalW;

            // Baked illumination from the 3 warm overhead pendant lamps at z = {-0.96, 0, +0.96}
            double light = 0.0;
            for (double lz : {-0.96, 0.0, +0.96}) {
                double dx = wx;
                double dz = wz - lz;
                double d2 = dx * dx + dz * dz;
                light += 0.42 / (1.0 + d2 * 0.65);
            }
            light = std::clamp(0.56 + light, 0.52, 1.12);

            // Subtle cushion-edge ambient occlusion darkening right along the rails
            double edgeX = std::max(0.0, hw - std::abs(wx));
            double edgeZ = std::max(0.0, hl - std::abs(wz));
            double minEdge = std::min(edgeX, edgeZ);
            double cushionAO = 0.78 + 0.22 * std::clamp(minEdge / 0.055, 0.0, 1.0);

            // Fine wool weave grain
            double grain = (weaveNoise(px, py) - 0.5) * 0.045;
            double shade = light * cushionAO + grain;

            // Rich luminous Strachan No. 10 tournament green baize
            double r = 22.0 * shade;
            double g = 132.0 * shade;
            double b = 64.0 * shade;

            // Crisp chalk-white WPBSA markings (Baulk line, "D" semicircle, and spots)
            bool isMarking = false;
            const double lineHalfW = 0.0024;
            // Baulk line spanning playing width
            if (std::abs(wz - baulkZ) <= lineHalfW && std::abs(wx) <= hw) {
                isMarking = true;
            }
            // "D" semicircle extending toward +Z (baulk cushion)
            if (wz >= baulkZ) {
                double dr = std::sqrt(wx * wx + (wz - baulkZ) * (wz - baulkZ));
                if (std::abs(dr - dRad) <= lineHalfW) {
                    isMarking = true;
                }
            }
            // Official spot markers (small 6 mm chalk dots)
            constexpr BallColor kSpots[] = {
                BallColor::Yellow, BallColor::Green, BallColor::Brown,
                BallColor::Blue, BallColor::Pink, BallColor::Black
            };
            for (BallColor sc : kSpots) {
                Vec2 sp = geom.spotForColor(sc);
                double ds = std::sqrt((wx - sp.x) * (wx - sp.x) + (wz - sp.z) * (wz - sp.z));
                if (ds <= 0.0065) {
                    isMarking = true;
                    break;
                }
            }

            if (isMarking) {
                r = 224.0 * std::min(1.05, light);
                g = 234.0 * std::min(1.05, light);
                b = 218.0 * std::min(1.05, light);
            }

            size_t idx = (static_cast<size_t>(py) * texW + px) * 4;
            pixels[idx + 0] = static_cast<uint8_t>(std::clamp(r, 0.0, 255.0));
            pixels[idx + 1] = static_cast<uint8_t>(std::clamp(g, 0.0, 255.0));
            pixels[idx + 2] = static_cast<uint8_t>(std::clamp(b, 0.0, 255.0));
            pixels[idx + 3] = 255;
        }
    }

    Image img{};
    img.data = pixels.data();
    img.width = texW;
    img.height = texH;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;

    baizeTexture_ = LoadTextureFromImage(img);
    GenTextureMipmaps(&baizeTexture_);
    SetTextureFilter(baizeTexture_, TEXTURE_FILTER_TRILINEAR);
}

void TableMesh::draw(const TableGeometry& geom, bool highlightDZone,
                     const app::AppSettings& /*settings*/) const {
    if (!initialized_) return;

    const TableSpec& s = geom.spec();
    const float hw = static_cast<float>(s.halfWidth());
    const float hl = static_cast<float>(s.halfLength());
    const float cCut = static_cast<float>(geom.cornerCutOffset());
    const float mCut = static_cast<float>(geom.middleCutOffset());
    const float cushH = static_cast<float>(s.cushionHeight + 0.005);

    // 1. Slate playing surface with baked baize texture
    DrawModel(clothPlane_, {0.0f, 0.0f, 0.0f}, 1.0f, WHITE);

    // Optional soft highlight inside the "D" during cue-ball placement
    if (highlightDZone) {
        const float bz = static_cast<float>(s.baulkLineZ());
        const float dr = static_cast<float>(s.dRadius);
        const int segs = 28;
        rlDisableBackfaceCulling();
        rlBegin(RL_TRIANGLES);
        rlColor4ub(235, 205, 110, 48);
        for (int i = 0; i < segs; ++i) {
            float a0 = kPi * static_cast<float>(i) / segs;
            float a1 = kPi * static_cast<float>(i + 1) / segs;
            rlVertex3f(0.0f, 0.0018f, bz);
            rlVertex3f(std::cos(a0) * dr, 0.0018f, bz + std::sin(a0) * dr);
            rlVertex3f(std::cos(a1) * dr, 0.0018f, bz + std::sin(a1) * dr);
        }
        rlEnd();
        rlEnableBackfaceCulling();
    }

    // 2. Dark recessed pocket drop wells (flush above cloth inside pocket mouth, zero Z-fighting)
    for (const auto& p : geom.pockets()) {
        float px = static_cast<float>(p.dropCenter.x);
        float pz = static_cast<float>(p.dropCenter.z);
        float pr = static_cast<float>(p.dropRadius + 0.008);
        DrawCylinder({px, -0.055f, pz}, pr, pr, 0.0575f, 20, Color{8, 6, 5, 255});
    }

    // 3. Baize-covered rubber cushions (matching exact straight rails + curved knuckles)
    const Color cushionGreen{20, 108, 52, 255};
    const float cushDepth = 0.052f;
    const float cushCenterY = cushH * 0.5f;

    // Top & Baulk cushions
    const float endLen = (hw - cCut) * 2.0f;
    DrawCube({0.0f, cushCenterY, -hl - cushDepth * 0.5f}, endLen, cushH, cushDepth, cushionGreen);
    DrawCube({0.0f, cushCenterY, +hl + cushDepth * 0.5f}, endLen, cushH, cushDepth, cushionGreen);

    // 4 Side cushions (Left/Right × Upper/Lower)
    const float sideSegLen = (hl - cCut) - mCut;
    const float sideSegMidZ = mCut + sideSegLen * 0.5f;
    for (float sx : {-1.0f, 1.0f}) {
        float cx = sx * (hw + cushDepth * 0.5f);
        DrawCube({cx, cushCenterY, -sideSegMidZ}, cushDepth, cushH, sideSegLen, cushionGreen);
        DrawCube({cx, cushCenterY, +sideSegMidZ}, cushDepth, cushH, sideSegLen, cushionGreen);
    }

    // 12 Curved WPBSA pocket knuckles (exact cylinders matching TableGeometry::knuckles)
    for (const auto& k : geom.knuckles()) {
        DrawCylinder({static_cast<float>(k.center.x), 0.0005f, static_cast<float>(k.center.z)},
                     static_cast<float>(k.radius), static_cast<float>(k.radius),
                     cushH, 18, cushionGreen);
    }

    // 4. Polished Mahogany Wood Rails, Skirt & Antique Brass Pocket Plates
    const Color mahoganyTop{96, 46, 22, 255};
    const Color mahoganySkirt{66, 30, 15, 255};
    const Color brassPlate{204, 166, 76, 255};
    const Color leatherNet{46, 24, 14, 255};

    const float railW = 0.115f;
    const float railH = 0.056f;
    const float railY = cushH * 0.5f + 0.008f;
    const float outerHW = hw + cushDepth + railW * 0.5f;
    const float outerHL = hl + cushDepth + railW * 0.5f;

    // Mahogany rail timber spans
    DrawCube({0.0f, railY, -outerHL}, (hw - cCut) * 2.0f + 0.06f, railH, railW, mahoganyTop);
    DrawCube({0.0f, railY, +outerHL}, (hw - cCut) * 2.0f + 0.06f, railH, railW, mahoganyTop);
    for (float sx : {-1.0f, 1.0f}) {
        DrawCube({sx * outerHW, railY, -sideSegMidZ}, railW, railH, sideSegLen + 0.02f, mahoganyTop);
        DrawCube({sx * outerHW, railY, +sideSegMidZ}, railW, railH, sideSegLen + 0.02f, mahoganyTop);
    }

    // Brass corner & middle pocket plates + dark leather pocket baskets underneath
    for (const auto& p : geom.pockets()) {
        float bx = static_cast<float>(p.dropCenter.x);
        float bz = static_cast<float>(p.dropCenter.z);
        if (p.isCorner) {
            float sx = (bx >= 0.0f) ? 1.0f : -1.0f;
            float sz = (bz >= 0.0f) ? 1.0f : -1.0f;
            DrawCylinder({sx * (hw + 0.095f), 0.002f, sz * (hl + 0.095f)},
                         0.088f, 0.088f, railH - 0.002f, 16, brassPlate);
            DrawCylinder({bx, -0.18f, bz}, 0.052f, 0.044f, 0.17f, 14, leatherNet);
        } else {
            float sx = (bx >= 0.0f) ? 1.0f : -1.0f;
            DrawCylinder({sx * (hw + 0.125f), 0.002f, 0.0f},
                         0.068f, 0.068f, railH - 0.002f, 16, brassPlate);
            DrawCylinder({bx, -0.18f, bz}, 0.048f, 0.040f, 0.17f, 14, leatherNet);
        }
    }

    // Under-slate mahogany bed skirt (top face at y = -0.025, cleanly below y = 0 slate to prevent Z-fighting!)
    const float skirtW = (hw + cushDepth + railW) * 2.0f - 0.04f;
    const float skirtL = (hl + cushDepth + railW) * 2.0f - 0.04f;
    DrawCube({0.0f, -0.145f, 0.0f}, skirtW, 0.24f, skirtL, mahoganySkirt);

    // 8 heavyweight snooker table legs (WPBSA full-size 12ft slate tables stand on 8 legs!)
    const float legX = hw + 0.06f;
    const float legTopY = -0.22f;
    const float legH = 0.64f;
    constexpr float kLegZs[] = {-1.55f, -0.52f, +0.52f, +1.55f};
    for (float lx : {-legX, +legX}) {
        for (float lz : kLegZs) {
            DrawCylinder({lx, legTopY - legH, lz}, 0.068f, 0.082f, legH, 12, mahoganyTop);
            // Brass foot ferrule
            DrawCylinder({lx, legTopY - legH, lz}, 0.072f, 0.072f, 0.045f, 12, brassPlate);
        }
    }
}

} // namespace snooker::renderer
