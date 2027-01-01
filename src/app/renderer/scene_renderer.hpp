#pragma once

#include "app/ball_trails.hpp"

#include "app/app_settings.hpp"
#include "app/career/looks.hpp"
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

#include <array>
#include <cstddef>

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
    // The room it stands in. At once when the scene is up.
    void setRoom(rooms::Room room);
    void setBoard(const rooms::Picture& picture) { club_.setBoard(picture); } // The arena's screens
    rooms::Room room() const { return room_; }
    void expectRoom(rooms::Room room) { club_.expect(room); } // Its pictures are painted on another thread meanwhile
    bool roomPainted(rooms::Room room) const { return club_.painted(room); }
    void pollRooms() { club_.poll(); }                        // Every frame
    // At once when the scene is up.
    void setCloth(const career::ClothLook& cloth);
    // The cues in use, by either side, and the one on show in the showroom. Any change makes the pictures that are
    // missing and drops the rest, so none while the balls roll.
    void setCues(const cues::CueSet& mine, const cues::CueSet& theirs);
    void showCue(const cues::Choice& cue);
    void waitForCues(bool wait) { cue_.setWait(wait); } // Else a new one is the house cue until it is painted
    const cues::Choice& cueOnShow() const; // In the showroom: the last one until the one asked for is painted
    bool cuesReady() const;       // Every one of these has its picture
    int drawnStyle(const cues::Choice& cue) const { return cue_.drawnStyle(cue); } // The house cue's for one never asked for
    std::size_t cueBytes() const { return cue_.bytes(); }
    // Window size changed (HDR targets).
    void resize(int width, int height);
    bool hdrActive() const { return post_.ready(); }
    const SceneTarget& target() const { return target_; }
    int qualityLevel() const { return preset_.level; }
    int shaderCompiles() const { return shaderCompiles_; } // 1 for a whole session: see init()

    // Clears, draws the 3D scene (and post-processing) into the current framebuffer.
    void render(const SceneFrame& f);
    // The cue on show, large on a dark ground, instead of the table. It fills the window down to `bottom` (0..1).
    void renderShowroom(float turn, float bottom);

    SceneLighting& lighting() { return light_; }
    const ClothParams& cloth() const { return cloth_; }

private:
    PbrShader pbr_;
    TableMesh table_;
    BallRenderer balls_;
    CueRenderer cue_;
    ClubScene club_;
    TableKind tableKind_ = TableKind::Chinese;
    PostProcess post_;
    Texture2D glow_{}; // Behind the cue on show
    SceneTarget target_;
    rooms::Room room_ = rooms::Room::Plain;
    SceneLighting light_{};
    ClothParams cloth_{};
    app::QualityPreset preset_{};
    double ballRadius_ = 0.028575;
    bool ready_ = false;
    int shaderCompiles_ = 0;
    TableStyle style_ = TableStyle::Tour;
    career::ClothLook clothLook_ = career::cloths()[0];
    std::array<cues::Choice, 2 * cues::kTypes + 2> cues_{}; // Mine, theirs, the one on show, and the one asked for in its place

    float lampY_ = 0.0f;

    void makeCues();
    void buildRoom();
    void unloadScene(); // Everything but the shader
    void buildCloth(const TableGeometry& geom, GameRulesetType mode);
};

} // namespace snooker::renderer
