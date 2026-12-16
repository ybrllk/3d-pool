#include "app/renderer/table_mesh.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace snooker::renderer {

namespace {
constexpr float kPi = 3.1415926535f;

inline float weaveNoise(int x, int y) {
    uint32_t h = static_cast<uint32_t>(x * 374761393u + y * 668265263u);
    h = (h ^ (h >> 13)) * 1274126177u;
    h = h ^ (h >> 16);
    return static_cast<float>(h & 0xFFu) / 255.0f;
}
} // namespace

void TableMesh::init(const TableGeometry& geom, const ClubLitShader& litShader) {
    if (initialized_) return;
    generateBaizeTexture(geom);

    const float w = static_cast<float>(geom.spec().playWidth + 0.18);
    const float l = static_cast<float>(geom.spec().playLength + 0.18);
    clothPlane_ = LoadModelFromMesh(GenMeshPlane(w, l, 1, 1));
    clothPlane_.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = baizeTexture_;

    unitCube_ = LoadModelFromMesh(GenMeshCube(1.0f, 1.0f, 1.0f));
    unitCube_.materials[0].shader = litShader.shader();

    // GenMeshCylinder creates a cylinder with base at y=0 and top at y=height
    unitCyl_ = LoadModelFromMesh(GenMeshCylinder(1.0f, 1.0f, 22));
    unitCyl_.materials[0].shader = litShader.shader();

    initialized_ = true;
}

void TableMesh::shutdown() {
    if (!initialized_) return;
    UnloadModel(clothPlane_);
    UnloadModel(unitCube_);
    UnloadModel(unitCyl_);
    UnloadTexture(baizeTexture_);
    initialized_ = false;
}

void TableMesh::drawLitBox(const ClubLitShader& lit, Vector3 center, Vector3 size,
                           Color color, float roughness, float metallic, int matType) const {
    lit.setMaterial(color, roughness, metallic, matType);
    Matrix mat = MatrixMultiply(MatrixScale(size.x, size.y, size.z),
                                MatrixTranslate(center.x, center.y, center.z));
    Model m = unitCube_;
    m.transform = mat;
    DrawModel(m, {0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
}

void TableMesh::drawLitCyl(const ClubLitShader& lit, Vector3 bottomCenter, float radius, float height,
                           Color color, float roughness, float metallic, int matType) const {
    lit.setMaterial(color, roughness, metallic, matType);
    Matrix mat = MatrixMultiply(MatrixScale(radius, height, radius),
                                MatrixTranslate(bottomCenter.x, bottomCenter.y, bottomCenter.z));
    Model m = unitCyl_;
    m.transform = mat;
    DrawModel(m, {0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
}

void TableMesh::generateBaizeTexture(const TableGeometry& geom) {
    // High-res 1024x2048 cloth texture for crisp baulk/"D" lines, fine wool weave, and sharp dark pocket wells
    const int texW = 1024;
    const int texH = 2048;
    const double totalW = geom.spec().playWidth + 0.18;
    const double totalL = geom.spec().playLength + 0.18;
    const double hw = geom.spec().halfWidth();
    const double hl = geom.spec().halfLength();
    const double baulkZ = geom.spec().baulkLineZ();
    const double dRad = geom.spec().dRadius;

    std::vector<uint8_t> pixels(static_cast<size_t>(texW) * texH * 4);

    for (int py = 0; py < texH; ++py) {
        double v = (static_cast<double>(py) + 0.5) / static_cast<double>(texH);
        double wz = (v - 0.5) * totalL;

        for (int px = 0; px < texW; ++px) {
            double u = (static_cast<double>(px) + 0.5) / static_cast<double>(texW);
            double wx = (u - 0.5) * totalW;

            // Check if pixel falls inside any of the 6 recessed pocket drop holes
            double minPocketEdge = 10.0;
            bool insidePocketVoid = false;
            for (const auto& p : geom.pockets()) {
                double dx = wx - p.dropCenter.x;
                double dz = wz - p.dropCenter.z;
                double d = std::sqrt(dx * dx + dz * dz);
                double holeR = p.dropRadius + 0.009;
                if (d <= holeR) {
                    insidePocketVoid = true;
                    break;
                }
                minPocketEdge = std::min(minPocketEdge, d - holeR);
            }

            if (insidePocketVoid) {
                size_t idx = (static_cast<size_t>(py) * texW + px) * 4;
                pixels[idx + 0] = 5;
                pixels[idx + 1] = 4;
                pixels[idx + 2] = 4;
                pixels[idx + 3] = 255;
                continue;
            }

            // Baked warm illumination from the 3 overhead pendant lamps at z = {-0.96, 0, +0.96}
            double light = 0.0;
            for (double lz : {-0.96, 0.0, +0.96}) {
                double dx = wx;
                double dz = wz - lz;
                double d2 = dx * dx + dz * dz;
                light += 0.44 / (1.0 + d2 * 0.58);
            }
            light = std::clamp(0.62 + light, 0.58, 1.18);

            // Cushion-edge contact ambient occlusion & pocket-lip bevel darkening
            double edgeX = std::max(0.0, hw - std::abs(wx));
            double edgeZ = std::max(0.0, hl - std::abs(wz));
            double minEdge = std::min(edgeX, edgeZ);
            double cushionAO = 0.72 + 0.28 * std::clamp(minEdge / 0.048, 0.0, 1.0);
            double pocketLipAO = 0.55 + 0.45 * std::clamp(minPocketEdge / 0.022, 0.0, 1.0);

            // Subtle directional Strachan baize wool nap texture
            double grain = (weaveNoise(px, py) - 0.5) * 0.045;
            double shade = light * cushionAO * pocketLipAO + grain;

            // Rich luminous Strachan No. 10 tournament emerald baize
            double r = 20.0 * shade;
            double g = 136.0 * shade;
            double b = 66.0 * shade;

            // Crisp chalk-white WPBSA markings (Baulk line, "D" semicircle, and spots)
            bool isMarking = false;
            const double lineHalfW = 0.0020;
            if (std::abs(wz - baulkZ) <= lineHalfW && std::abs(wx) <= hw) {
                isMarking = true;
            }
            if (wz >= baulkZ) {
                double dr = std::sqrt(wx * wx + (wz - baulkZ) * (wz - baulkZ));
                if (std::abs(dr - dRad) <= lineHalfW) {
                    isMarking = true;
                }
            }
            constexpr BallColor kSpots[] = {
                BallColor::Yellow, BallColor::Green, BallColor::Brown,
                BallColor::Blue, BallColor::Pink, BallColor::Black
            };
            for (BallColor sc : kSpots) {
                Vec2 sp = geom.spotForColor(sc);
                double ds = std::sqrt((wx - sp.x) * (wx - sp.x) + (wz - sp.z) * (wz - sp.z));
                if (ds <= 0.0062) {
                    isMarking = true;
                    break;
                }
            }

            if (isMarking) {
                r = 228.0 * std::min(1.05, light);
                g = 236.0 * std::min(1.05, light);
                b = 222.0 * std::min(1.05, light);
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

void TableMesh::draw(const TableGeometry& geom, const ClubLitShader& litShader,
                     bool highlightDZone, const app::AppSettings& /*settings*/) const {
    if (!initialized_) return;

    const TableSpec& s = geom.spec();
    const float hw = static_cast<float>(s.halfWidth());
    const float hl = static_cast<float>(s.halfLength());
    const float cCut = static_cast<float>(geom.cornerCutOffset());
    const float mCut = static_cast<float>(geom.middleCutOffset());
    const float cushH = static_cast<float>(s.cushionHeight + 0.004);

    // 1. Slate playing surface with baked baize texture + sharp black pocket cutouts
    DrawModel(clothPlane_, {0.0f, 0.0f, 0.0f}, 1.0f, WHITE);

    // Optional soft highlight inside the "D" during cue-ball placement
    if (highlightDZone) {
        const float bz = static_cast<float>(s.baulkLineZ());
        const float dr = static_cast<float>(s.dRadius);
        const int segs = 32;
        rlDisableBackfaceCulling();
        rlBegin(RL_TRIANGLES);
        rlColor4ub(240, 212, 118, 52);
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

    // 2. 3D-Lit Baize Cushions (two-tier beveled look: main rubber body + crisp lit upper lip)
    const Color cushionGreen{22, 128, 60, 255};
    const Color cushionShadow{15, 92, 42, 255};
    const float cushDepth = 0.052f;
    const float cushCenterY = cushH * 0.5f;

    const float endLen = (hw - cCut) * 2.0f;
    drawLitBox(litShader, {0.0f, cushCenterY, -hl - cushDepth * 0.5f}, {endLen, cushH, cushDepth}, cushionGreen, 0.85f, 0.0f, 1);
    drawLitBox(litShader, {0.0f, cushCenterY, +hl + cushDepth * 0.5f}, {endLen, cushH, cushDepth}, cushionGreen, 0.85f, 0.0f, 1);

    const float sideSegLen = (hl - cCut) - mCut;
    const float sideSegMidZ = mCut + sideSegLen * 0.5f;
    for (float sx : {-1.0f, 1.0f}) {
        float cx = sx * (hw + cushDepth * 0.5f);
        drawLitBox(litShader, {cx, cushCenterY, -sideSegMidZ}, {cushDepth, cushH, sideSegLen}, cushionGreen, 0.85f, 0.0f, 1);
        drawLitBox(litShader, {cx, cushCenterY, +sideSegMidZ}, {cushDepth, cushH, sideSegLen}, cushionGreen, 0.85f, 0.0f, 1);
    }

    // 12 Curved WPBSA pocket knuckles (smoothly rounded cylinders matching exact physics arcs)
    for (const auto& k : geom.knuckles()) {
        drawLitCyl(litShader, {static_cast<float>(k.center.x), 0.0005f, static_cast<float>(k.center.z)},
                   static_cast<float>(k.radius), cushH, cushionShadow, 0.85f, 0.0f, 1);
    }

    // 3. Varnished Mahogany Rails, Decorative Trim & High-Contrast Tournament Pockets!
    const Color mahoganyTop{112, 52, 24, 255};
    const Color mahoganyTrim{74, 32, 14, 255};
    const Color mahoganySkirt{64, 28, 13, 255};
    const Color brassPlate{218, 178, 82, 255};
    const Color blackLeather{24, 18, 16, 255};
    const Color pocketVoid{4, 4, 4, 255};

    const float railW = 0.118f;
    const float railH = 0.056f;
    const float railY = cushH * 0.5f + 0.009f;
    const float outerHW = hw + cushDepth + railW * 0.5f;
    const float outerHL = hl + cushDepth + railW * 0.5f;

    // Mahogany rail beams (top face slightly proud of green cushions, just like real Star/Riley tables)
    drawLitBox(litShader, {0.0f, railY, -outerHL}, {endLen + 0.02f, railH, railW}, mahoganyTop, 0.28f, 0.05f, 2);
    drawLitBox(litShader, {0.0f, railY, +outerHL}, {endLen + 0.02f, railH, railW}, mahoganyTop, 0.28f, 0.05f, 2);
    for (float sx : {-1.0f, 1.0f}) {
        drawLitBox(litShader, {sx * outerHW, railY, -sideSegMidZ}, {railW, railH, sideSegLen + 0.01f}, mahoganyTop, 0.28f, 0.05f, 2);
        drawLitBox(litShader, {sx * outerHW, railY, +sideSegMidZ}, {railW, railH, sideSegLen + 0.01f}, mahoganyTop, 0.28f, 0.05f, 2);
    }

    // Subtle inlaid brass sight dots along the mahogany rails (helps judge angles on 12ft table!)
    for (float sx : {-1.0f, 1.0f}) {
        for (float sz : {-1.34f, -0.892f, -0.446f, +0.446f, +0.892f, +1.34f}) {
            drawLitCyl(litShader, {sx * outerHW, railY + railH * 0.5f - 0.001f, sz}, 0.0055f, 0.002f, brassPlate, 0.20f, 0.85f, 3);
        }
    }
    for (float sz : {-1.0f, 1.0f}) {
        for (float sx : {-0.445f, 0.0f, +0.445f}) {
            drawLitCyl(litShader, {sx, railY + railH * 0.5f - 0.001f, sz * outerHL}, 0.0055f, 0.002f, brassPlate, 0.20f, 0.85f, 3);
        }
    }

    // UNMISTAKABLE 6 WPBSA TOURNAMENT POCKETS (HOLLOW OPEN DROP HOLES!):
    //   1. Deep recessed jet-black pocket opening cut cleanly into the baize & slate
    //   2. Hollow curved U-shaped black leather pocket collar wrapping ONLY the outer back half
    //   3. Gleaming antique brass outer horseshoe plate wrapping outside the leather collar
    //   4. Dark leather pocket net hanging underneath the open hole
    const float collarH = railH + 0.012f;
    for (const auto& p : geom.pockets()) {
        float bx = static_cast<float>(p.dropCenter.x);
        float bz = static_cast<float>(p.dropCenter.z);
        float dropR = static_cast<float>(p.dropRadius);

        // Outward unit direction pointing from table center out through the back of this pocket
        float outAngle = 0.0f;
        if (p.isCorner) {
            float sx = (bx >= 0.0f) ? 1.0f : -1.0f;
            float sz = (bz >= 0.0f) ? 1.0f : -1.0f;
            outAngle = std::atan2(sz, sx);
        } else {
            outAngle = (bx >= 0.0f) ? 0.0f : kPi;
        }

        // Deep open black pocket throat well (flush at y = 0.0012 inside the pocket drop opening)
        drawLitCyl(litShader, {bx, -0.060f, bz}, dropR + 0.004f, 0.0612f, pocketVoid, 1.0f, 0.0f, 0);

        // Hollow U-shaped horseshoe back wall (9 overlapping slender posts along outer 185 deg arc)
        // Leaves the entire drop circle 100% hollow & visibly open from Cue POV, Orbit, and Overhead!
        const int arcSegs = 9;
        const float arcHalfSpan = 1.62f; // ~93 deg on each side of outward vector
        const float leatherArcR = dropR + 0.016f;
        const float brassArcR   = dropR + 0.036f;

        for (int i = 0; i < arcSegs; ++i) {
            float t = -1.0f + 2.0f * (static_cast<float>(i) / static_cast<float>(arcSegs - 1));
            float ang = outAngle + t * arcHalfSpan;
            float ca = std::cos(ang);
            float sa = std::sin(ang);

            // Inner black leather horseshoe rim
            drawLitCyl(litShader, {bx + ca * leatherArcR, 0.0f, bz + sa * leatherArcR},
                       0.014f, collarH, blackLeather, 0.52f, 0.04f, 0);
            // Outer gleaming antique brass horseshoe rail plate
            drawLitCyl(litShader, {bx + ca * brassArcR, 0.002f, bz + sa * brassArcR},
                       0.022f, railH + 0.004f, brassPlate, 0.20f, 0.90f, 3);
        }

        // Dark leather pocket basket hanging below the open hole
        drawLitCyl(litShader, {bx, -0.22f, bz}, dropR + 0.008f, 0.17f, mahoganyTrim, 0.78f, 0.0f, 0);
    }

    // 4. Under-slate mahogany bed skirt (top at y = -0.025, zero Z-fighting) & 8 heavyweight tournament legs
    const float skirtW = (hw + cushDepth + railW) * 2.0f - 0.04f;
    const float skirtL = (hl + cushDepth + railW) * 2.0f - 0.04f;
    drawLitBox(litShader, {0.0f, -0.145f, 0.0f}, {skirtW, 0.24f, skirtL}, mahoganySkirt, 0.38f, 0.04f, 2);

    const float legX = hw + 0.06f;
    const float legBottomY = -0.86f;
    const float legH = 0.64f;
    constexpr float kLegZs[] = {-1.55f, -0.52f, +0.52f, +1.55f};
    for (float lx : {-legX, +legX}) {
        for (float lz : kLegZs) {
            drawLitCyl(litShader, {lx, legBottomY, lz}, 0.074f, legH, mahoganyTop, 0.34f, 0.04f, 2);
            drawLitCyl(litShader, {lx, legBottomY, lz}, 0.078f, 0.055f, brassPlate, 0.22f, 0.88f, 3);
        }
    }
}

} // namespace snooker::renderer
