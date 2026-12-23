#include "app/renderer/scene_renderer.hpp"
#include "app/renderer/trail_renderer.hpp"

#include <rlgl.h>

#include <array>

namespace snooker::renderer {

bool SceneRenderer::init(const TableGeometry& geom, GameRulesetType mode, app::GraphicsQuality quality,
                         int width, int height) {
    unloadScene();
    preset_ = app::presetFor(quality);
    // One shader serves every table, mode and quality. Compiling it takes a second or more on
    // slow drivers, so it survives rebuilds.
    if (!pbr_.ready()) {
        ++shaderCompiles_;
        if (!pbr_.init()) return false;
    }
    light_ = SceneLighting{};
    light_.canopyCenter.y = static_cast<float>(geom.spec().railTopY) + 1.0f;
    setTable(geom, mode);
    balls_.init(pbr_, preset_.level);
    cue_.init(pbr_, preset_.level, cueLook_);
    club_.init(pbr_, light_, table_.floorY(), preset_.level);
    if (preset_.hdrBloom) post_.init(width, height); // Falls back to direct tonemapping if unsupported
    if (!post_.ready()) target_.init(width, height, preset_);
    ready_ = true;
    return true;
}

void SceneRenderer::shutdown() {
    unloadScene();
    pbr_.shutdown();
}

void SceneRenderer::unloadScene() {
    target_.shutdown();
    post_.shutdown();
    club_.shutdown();
    cue_.shutdown();
    balls_.shutdown();
    table_.shutdown();
    ready_ = false;
}

void SceneRenderer::setTable(const TableGeometry& geom, GameRulesetType mode) {
    ballRadius_ = geom.spec().ballRadius;
    table_.init(geom, pbr_, preset_.level, style_);
    buildCloth(geom, mode);
    cloth_.railTop = table_.railTopShade();
    cloth_.railCaps = table_.railCaps();
}

void SceneRenderer::setLooks(const career::ClothLook& cloth, const career::CueLook& cue) {
    clothLook_ = cloth;
    cueLook_ = cue;
    if (!ready_) return;
    cloth_.clothColor = {cloth.linear[0], cloth.linear[1], cloth.linear[2]};
    cue_.init(pbr_, preset_.level, cue);
}

void SceneRenderer::resize(int width, int height) {
    post_.resize(width, height);
    target_.resize(width, height);
}

void SceneRenderer::buildCloth(const TableGeometry& geom, GameRulesetType mode) {
    const TableSpec& s = geom.spec();
    cloth_ = ClothParams{};
    cloth_.halfWidth = static_cast<float>(s.halfWidth());
    cloth_.halfLength = static_cast<float>(s.halfLength());
    cloth_.cushionDepth = 0.05f;
    cloth_.railOuter = static_cast<float>(s.outerWidth * 0.5 - s.halfWidth());
    cloth_.clothColor = {clothLook_.linear[0], clothLook_.linear[1], clothLook_.linear[2]};
    if (mode == GameRulesetType::Snooker) {
        cloth_.markMode = 1;
        cloth_.lineZ = static_cast<float>(s.baulkLineZ());
        cloth_.dRadius = static_cast<float>(s.dRadius);
        const BallColor spots[6] = {BallColor::Yellow, BallColor::Green, BallColor::Brown,
                                    BallColor::Blue,   BallColor::Pink,  BallColor::Black};
        for (int i = 0; i < 6; ++i) {
            const Vec2 p = geom.spotForColor(spots[i]);
            cloth_.spots[i] = {static_cast<float>(p.x), static_cast<float>(p.z), 0.0032f};
        }
        cloth_.spotCount = 6;
    } else {
        cloth_.markMode = 0;
        cloth_.lineZ = static_cast<float>(s.headStringZ);
        cloth_.spots[0] = {0.0f, static_cast<float>(s.footSpotZ), 0.0045f};
        cloth_.spots[1] = {0.0f, static_cast<float>(s.headStringZ), 0.0035f};
        cloth_.spots[2] = {0.0f, 0.0f, 0.0030f};
        cloth_.spotCount = 3;
    }
    for (int i = 0; i < 6; ++i) {
        const auto& p = geom.pockets()[i];
        cloth_.pockets[i] = {static_cast<float>(p.dropCenter.x), static_cast<float>(p.dropCenter.z),
                             static_cast<float>(p.dropRadius + geom.spec().pocketEdgeRadius)};
    }
}

void SceneRenderer::render(const SceneFrame& f) {
    if (!ready_ || f.table == nullptr) return;
    const bool hdr = post_.ready();
    if (hdr) post_.beginScene();
    else target_.begin();
    ClearBackground(BLACK);
    BeginMode3D(f.camera);
    const bool scaled = !hdr && target_.ready();
    const Vector2 res{static_cast<float>(scaled ? target_.width() : GetRenderWidth()),
                      static_cast<float>(scaled ? target_.height() : GetRenderHeight())};
    pbr_.beginFrame(f.camera, light_, cloth_, preset_.level, !hdr, res, static_cast<float>(GetTime()));
    std::array<Vector4, 24> occ{};
    const int n = BallRenderer::collectOccluders(*f.table, ballRadius_, occ.data(), static_cast<int>(occ.size()));
    pbr_.setBallOccluders(occ.data(), n);

    balls_.draw(pbr_, *f.table, ballRadius_);
    if (f.showCue) cue_.drawCue(pbr_, f.table->cueBall().pos, ballRadius_, f.cue);
    table_.draw(pbr_);
    club_.draw(pbr_, light_, f.hideCanopy);
    if (f.showAim) CueRenderer::drawAimAssist(f.preview, f.cue.aimYaw, ballRadius_, f.assist);
    if (f.showTarget) CueRenderer::drawTargetCircle(f.targetPos, f.targetRadius);
    if (f.showBox) CueRenderer::drawBreakBox(f.boxHalfX, f.boxZ0, f.boxZ1);
    if (f.showRing) CueRenderer::drawGroundRing(f.ringPos, ballRadius_ * f.ringScale, f.ringColor);
    if (f.showCall) CueRenderer::drawPocketCall(f.callPos, f.callRadius, static_cast<float>(GetTime()));
    if (f.trails) drawBallTrails(*f.trails, *f.table, ballRadius_);
    EndMode3D();
    if (hdr) {
        post_.endScene();
        post_.present();
    } else {
        target_.present();
    }
}

} // namespace snooker::renderer
