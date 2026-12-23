#pragma once

#include "app/ball_trails.hpp"

#include "app/app_settings.hpp"
#include "app/renderer/ball_renderer.hpp"
#include "app/renderer/club_scene.hpp"
#include "app/renderer/cue_renderer.hpp"
#include "app/renderer/pbr_shader.hpp"
#include "app/renderer/post_process.hpp"
#include "app/renderer/scene_target.hpp"
#include "app/renderer/table_mesh.hpp"
#include "core/ruleset_types.hpp"
#include "core/table_geometry.hpp"

#include <raylib.h>

namespace snooker::renderer {

// Everything the 3D pass needs for one frame.
struct SceneFrame {
    Camera3D camera{};
    const TableState* table = nullptr;
    bool hideCanopy = false;
    bool showCue = false;
    CuePose cue{};
    bool showAim = false;
    AimPreview preview{};
    AimAssist assist = AimAssist::Full;
    bool showCall = false;  // Called pocket marker (Heyball 8-ball)
    Vec3 callPos{};         // Pocket mouth, slate height
    float callRadius = 0.05f;
    bool showTarget = false; // Training: the circle to stop the white in
    Vec3 targetPos{};
    float targetRadius = 0.1f;
    bool showBox = false;   // Break box: where the cue ball may be placed
    float boxHalfX = 0.0f, boxZ0 = 0.0f, boxZ1 = 0.0f;
    bool showRing = false;  // Placement / selection ring
    Vec3 ringPos{};
    float ringScale = 1.0f;
    Color ringColor{255, 255, 255, 180};
    const app::BallTrails* trails = nullptr; // Shot trails on the cloth (null: off)
};

class SceneRenderer {
public:
    bool init(const TableGeometry& geom, GameRulesetType mode, app::GraphicsQuality quality, int width, int height);
    void shutdown();
    // Mode or table size changed: rebuild the table mesh and markings.
    void setTable(const TableGeometry& geom, GameRulesetType mode);
    // Cabinet style; takes effect on the next setTable / init.
    void setTableStyle(TableStyle style) { style_ = style; }
    // Cloth and cue finish; at once when the scene is up.
    void setLooks(const career::ClothLook& cloth, const career::CueLook& cue);
    // Window size changed (HDR targets).
    void resize(int width, int height);
    bool hdrActive() const { return post_.ready(); }
    const SceneTarget& target() const { return target_; }
    int qualityLevel() const { return preset_.level; }
    int shaderCompiles() const { return shaderCompiles_; } // 1 for a whole session: see init()

    // Clears, draws the 3D scene (and post-processing) into the current framebuffer.
    void render(const SceneFrame& f);

    SceneLighting& lighting() { return light_; }
    const ClothParams& cloth() const { return cloth_; }

private:
    PbrShader pbr_;
    TableMesh table_;
    BallRenderer balls_;
    CueRenderer cue_;
    ClubScene club_;
    PostProcess post_;
    SceneTarget target_;
    SceneLighting light_{};
    ClothParams cloth_{};
    app::QualityPreset preset_{};
    double ballRadius_ = 0.028575;
    bool ready_ = false;
    int shaderCompiles_ = 0;
    TableStyle style_ = TableStyle::ClassicGold;
    career::ClothLook clothLook_ = career::cloths()[0];
    career::CueLook cueLook_ = career::cues()[0];

    void unloadScene(); // Everything but the shader
    void buildCloth(const TableGeometry& geom, GameRulesetType mode);
};

} // namespace snooker::renderer
