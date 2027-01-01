#pragma once

#include "app/renderer/cue_line.hpp"

#include <raylib.h>

#include <array>

namespace snooker::renderer {

// Shading models understood by the unified fragment shader.
enum class ShadingModel : int {
    Standard = 0, // GGX metal/dielectric, roughness/metallic from texcoord2 (or override)
    Cloth = 1,    // Napped wool: sheen, weave, mode-aware markings, pocket holes, ball shadows
    Ball = 2,     // Phenolic resin with clearcoat, texture albedo
    Unlit = 3,    // Overlays: aim lines, ghost ball (alpha from colDiffuse)
    RailTop = 4,  // Position-based: cloth-covered cushion tops, black lacquer rail, gold inlay
    Emissive = 5, // It shines, or its light is saved in it. With a surface override: a polished floor
    Net = 6,      // Woven pocket net (clear between the threads)
    Cue = 7       // A painted cue handle: the picture's alpha is its finish (cues/cue_art.hpp)
};

// Per-frame scene parameters shared by every draw.
struct SceneLighting {
    Vector3 canopyCenter{0.0f, 1.05f, 0.0f};
    Vector2 canopyHalf{0.55f, 1.25f}; // Half extents along X (table width) and Z (table length)
    Vector3 canopyRadiance{4.6f, 4.4f, 4.1f};
    Vector3 ambientTop{0.060f, 0.057f, 0.055f};
    Vector3 ambientBottom{0.020f, 0.017f, 0.015f};
    Vector3 fillDir{0.35f, 0.80f, 0.48f};    // Hall rig fill (toward the light)
    Vector3 fillColor{0.55f, 0.52f, 0.48f};
    float exposure = 1.0f;
    int lamp = 0;         // rooms::Lamp: what the balls mirror
    float around = 1.0f; // How much of its light the hall keeps, away from the table
    bool mirrors = false; // Balls and lacquer show the lamp, the cloth and each other
    std::array<Vector4, 8> glows{}; // Lights in the hall: x, y, z, size
    std::array<Vector3, 8> glowColors{};
    int glowCount = 0;
};

// Table and markings data for the cloth shader.
struct ClothParams {
    float halfWidth = 0.63f;
    float halfLength = 1.27f;
    float cushionDepth = 0.05f;  // Nose line to where the black rail starts
    float railOuter = 0.14f;     // Nose line to cabinet edge
    Vector3 clothColor{0.0f, 0.0f, 0.0f}; // linear
    bool eight = false;                   // A faint 8 in the middle
    // Markings: 0 = pool (head string + spots), 1 = snooker (baulk line, D, colour spots)
    int markMode = 0;
    float lineZ = 0.635f;
    float dRadius = 0.0f;
    std::array<Vector3, 8> spots{}; // x, z, radius
    int spotCount = 0;
    std::array<Vector3, 6> pockets{}; // x, z, drop radius
    Vector4 railTop{0.012f, 0.012f, 0.012f, 0.0f}; // Rail top albedo (linear), w = 1: polished wood
    Vector4 railCaps{0.0f, 0.0f, 0.0f, 0.0f};      // Metal castings: corner reach, waist half-length, how dark; w = radius of the round corners
};

class PbrShader {
public:
    bool init();
    void shutdown();
    bool ready() const { return shader_.id != 0; }

    Shader& shader() { return shader_; }
    // For a mesh drawn with it, plain until it gets a picture. Every solid thing has a picture of the same kind: sides that
    // are powers of two, smaller copies, repeating. A driver may build its program anew for any other, in the middle of a match.
    Material material() const;
    // For pictures that lie over the rest and only glow or darken: a small program of its own, so that no driver builds
    // the big one a second time for them.
    Material sheerMaterial() const;

    // Call once per frame (inside BeginMode3D) before any draw.
    void beginFrame(const Camera3D& cam, const SceneLighting& light, const ClothParams& cloth,
                    int quality, bool tonemap, Vector2 resolution, float timeSeconds);
    // Up to 24 balls (x, y, z, radius) used for contact shadows and occlusion.
    void setBallOccluders(const Vector4* balls, int count);
    void setBallColors(const Vector3* colors, int count); // Linear, in the same order: what they look like in each other

    void setCueShade(const CueShade& cue); // The cue that keeps the lamp off the cloth and the rails

    void setModel(ShadingModel m);
    // Overrides texcoord2 roughness/metallic for meshes without per-vertex surface data.
    void setSurfaceOverride(bool enabled, float roughness = 0.5f, float metallic = 0.0f);
    void setClearcoat(float amount, float roughness = 0.06f);
    // For meshes whose vertex colours hold light worked out beforehand (TableModelPart::light) instead of a colour.
    // `relief`: how deep the pattern in the picture's alpha is (m).
    void setStoredLight(bool on, float relief = 0.0f);
    void setEmissive(Vector3 radiance);
    void setSheer(Vector3 radiance); // The light of what has the sheer material
    void setRoom(Vector4 room); // Half width, half length, floor, height while the room is drawn; all 0 for the rest

private:
    Shader shader_{}, sheer_{};
    Texture2D white_{};
    int locSheerEmissive_ = -1, locSheerExposure_ = -1, locSheerTonemap_ = -1, locSheerResolution_ = -1, locSheerTime_ = -1;
    int locViewPos_ = -1, locModel_ = -1, locOverride_ = -1, locClearcoat_ = -1, locStored_ = -1, locAround_ = -1, locEmissive_ = -1;
    int locLightCenter_ = -1, locLightHalf_ = -1, locLightRad_ = -1, locAmbTop_ = -1, locAmbBot_ = -1;
    int locFillDir_ = -1, locFillColor_ = -1;
    int locExposure_ = -1, locTonemap_ = -1, locResolution_ = -1, locQuality_ = -1, locTime_ = -1;
    int locBalls_ = -1, locBallCount_ = -1, locBallColor_ = -1, locCueTip_ = -1, locCueButt_ = -1;
    int locLamp_ = -1, locMirrors_ = -1, locGlows_ = -1, locGlowColor_ = -1, locGlowCount_ = -1, locRoom_ = -1;
    int locTable_ = -1, locClothColor_ = -1, locClothEight_ = -1, locMarkMode_ = -1, locLineZ_ = -1, locDRadius_ = -1;
    int locSpots_ = -1, locSpotCount_ = -1, locPockets_ = -1, locRailTop_ = -1, locRailCaps_ = -1;
};

} // namespace snooker::renderer
