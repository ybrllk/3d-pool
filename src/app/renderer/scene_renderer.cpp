#include "app/renderer/scene_renderer.hpp"
#include "app/cues/cue_art.hpp"
#include "app/cues/cue_shape.hpp"
#include "app/renderer/procedural_textures.hpp"
#include "app/renderer/trail_renderer.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace snooker::renderer {

namespace {
SceneLighting lightIn(rooms::Room room) {
    const rooms::Light& l = rooms::lightOf(room);
    const auto v = [](rooms::Xyz c) { return Vector3{c.x, c.y, c.z}; };
    SceneLighting out;
    out.canopyRadiance = v(l.radiance);
    out.ambientTop = v(l.above);
    out.ambientBottom = v(l.below);
    out.fillColor = v(l.fill);
    out.exposure = l.exposure;
    out.lamp = static_cast<int>(l.lamp);
    out.mirrors = l.mirrors;
    out.around = l.around;
    out.glowCount = l.count;
    for (std::size_t i = 0; i < l.glows.size(); ++i) {
        const rooms::Glow& g = l.glows[i];
        out.glows[i] = {g.at.x, g.at.y, g.at.z, g.size};
        out.glowColors[i] = v(g.colour);
    }
    return out;
}
} // namespace

bool SceneRenderer::init(const TableGeometry& geom, GameRulesetType mode, app::GraphicsQuality quality,
                         int width, int height) {
    unloadScene();
    preset_ = app::presetFor(quality);
    // One shader serves every table, mode, room and quality. Compiling it takes a second or more on
    // slow drivers, so it survives rebuilds.
    if (!pbr_.ready()) {
        ++shaderCompiles_;
        if (!pbr_.init()) return false;
    }
    lampY_ = static_cast<float>(geom.spec().railTopY) + 1.0f;
    setTable(geom, mode);
    balls_.init(pbr_, preset_.level);
    cue_.init(pbr_, preset_.level);
    makeCues();
    buildRoom();
    if (preset_.hdrBloom) post_.init(width, height); // Falls back to direct tonemapping if unsupported
    if (!post_.ready()) target_.init(width, height, preset_);
    ready_ = true;
    return true;
}

void SceneRenderer::setRoom(rooms::Room room) {
    if (room == room_) return;
    room_ = room;
    if (ready_) buildRoom();
}

void SceneRenderer::buildRoom() {
    light_ = lightIn(room_);
    light_.canopyCenter.y = lampY_;
    for (Vector4& g : light_.glows) g.y += table_.floorY();
    club_.init(pbr_, light_, table_.floorY(), preset_.level, room_, tableKind_);
}

void SceneRenderer::shutdown() {
    unloadScene();
    cue_.shutdown();
    pbr_.shutdown();
    if (glow_.id != 0) UnloadTexture(glow_);
    glow_ = Texture2D{};
}

void SceneRenderer::unloadScene() {
    target_.shutdown();
    post_.shutdown();
    club_.shutdown();
    balls_.shutdown();
    table_.shutdown();
    ready_ = false;
}

void SceneRenderer::setTable(const TableGeometry& geom, GameRulesetType mode) {
    ballRadius_ = geom.spec().ballRadius;
    tableKind_ = geom.spec().kind;
    table_.init(geom, pbr_, preset_.level, cabinetFor(geom.spec().kind, style_));
    buildCloth(geom, mode);
    cloth_.railTop = table_.railTopShade();
    cloth_.railCaps = table_.railCaps();
}

void SceneRenderer::setCloth(const career::ClothLook& cloth) {
    clothLook_ = cloth;
    if (!ready_) return;
    cloth_.clothColor = {cloth.linear[0], cloth.linear[1], cloth.linear[2]};
    cloth_.eight = cloth.eight;
}

void SceneRenderer::setCues(const cues::CueSet& mine, const cues::CueSet& theirs) {
    const auto before = cues_;
    for (std::size_t t = 0; t < cues::kTypes; ++t) {
        cues_[t] = {mine[t], static_cast<cues::Type>(t)};
        cues_[cues::kTypes + t] = {theirs[t], static_cast<cues::Type>(t)};
    }
    if (cues_ != before) makeCues();
    cue_.poll();
}

namespace {
constexpr std::size_t kShown = 2 * cues::kTypes;
}

void SceneRenderer::showCue(const cues::Choice& cue) {
    cue_.poll();
    cues::Choice &shown = cues_[kShown], &asked = cues_.back();
    if (asked != cue) {
        if (cue_.ready(asked)) shown = asked;
        asked = cue;
        makeCues();
    }
    if (shown == asked || !cue_.ready(asked)) return; // The last one stays until this one is painted
    shown = asked;
    makeCues(); // Which lets go of the last one
}

const cues::Choice& SceneRenderer::cueOnShow() const { return cues_[kShown]; }

void SceneRenderer::makeCues() { cue_.setCues(cues_); }

bool SceneRenderer::cuesReady() const {
    return std::all_of(cues_.begin(), cues_.end(), [this](const cues::Choice& c) { return cue_.ready(c); });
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
    cloth_.eight = clothLook_.eight;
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
    pbr_.setCueShade(f.showCue ? cueShade(f.table->cueBall().pos, ballRadius_, f.cue, preset_.level) : CueShade{});
    if (light_.mirrors) {
        std::array<Vector3, 24> tones{};
        pbr_.setBallColors(tones.data(), BallRenderer::collectColors(*f.table, tones.data(), static_cast<int>(tones.size())));
    }

    balls_.draw(pbr_, *f.table, ballRadius_, f.camera, res.y);
    if (f.showCue) cue_.drawCue(pbr_, f.table->cueBall().pos, ballRadius_, f.cue);
    table_.draw(pbr_, f.camera.position.y);
    club_.draw(pbr_, f.hideCanopy);
    table_.drawNets(pbr_);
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

void SceneRenderer::renderShowroom(float turn, float bottom) {
    if (!ready_) return;
    const bool hdr = post_.ready();
    if (hdr) post_.beginScene();
    else target_.begin();
    const bool scaled = !hdr && target_.ready();
    const float w = static_cast<float>(scaled ? target_.width() : GetRenderWidth());
    const float h = static_cast<float>(scaled ? target_.height() : GetRenderHeight());
    ClearBackground(hdr ? Color{6, 7, 14, 255} : Color{16, 18, 34, 255}); // The first is still to be tone mapped
    // Shorter cues lie closer, so that each takes the same room. The handle is nearest.
    const cues::Choice& cue = cues_[kShown];
    const float len = static_cast<float>(cues::length(cue.type)), k = len / 1.47f;
    const Vector3 mid{0.0f, 0.75f, 0.0f};
    Camera3D cam{};
    cam.position = Vector3Add(mid, {0.26f * k, 0.14f * k, 1.62f * k});
    cam.up = {0.0f, 1.0f, 0.0f};
    cam.projection = CAMERA_PERSPECTIVE;
    // The cue keeps its place in the stage above the strip whatever the shape of the window
    const float stage = std::max(0.2f, bottom), aspect = w / (h * stage);
    const float halfWide = 0.455f; // Tangent of half the view across
    cam.fovy = 2.0f * std::atan(halfWide / aspect / stage) * RAD2DEG;
    cam.target = Vector3Add(mid, {0.135f * k, 0.085f * k - (1.0f - stage) * 1.62f * k * halfWide / aspect / stage, 0.0f});
    // A glow of the cue's colour behind it, equally bright for all
    const cues::Rgb c = cues::glowColour(cue.style);
    const double top = std::max({c.r, c.g, c.b, uint8_t{1}});
    const auto glow = [&](uint8_t v) { return static_cast<unsigned char>(hdr ? 34.0 * std::pow(v / top, 1.6) : 72.0 * v / top); };
    const Color inner{glow(c.r), glow(c.g), glow(c.b), 255};
    const float gw = hdr ? w : static_cast<float>(GetScreenWidth()), gh = hdr ? h : static_cast<float>(GetScreenHeight()); // A smaller target keeps the window's units
    if (glow_.id == 0) glow_ = proctex::upload(proctex::softGlow(1024), false);
    const float r = gh * stage * 1.15f;
    DrawTexturePro(glow_, {0.0f, 0.0f, static_cast<float>(glow_.width), static_cast<float>(glow_.height)}, {gw * 0.5f - r, gh * stage * 0.55f - r, 2.0f * r, 2.0f * r}, {}, 0.0f, inner);
    BeginMode3D(cam);
    pbr_.beginFrame(cam, light_, cloth_, preset_.level, !hdr, {w, h}, static_cast<float>(GetTime()));
    pbr_.setBallOccluders(nullptr, 0);
    pbr_.setCueShade({});
    const Vector3 tip = Vector3Add(mid, {-0.62f * k, -0.13f * k, -0.33f * k}), butt = Vector3Add(mid, {0.62f * k, 0.07f * k, 0.36f * k});
    const Vector3 along = Vector3Normalize(Vector3Subtract(butt, tip));
    cue_.drawAt(pbr_, cue, tip, Vector3Add(tip, Vector3Scale(along, len)), turn);
    EndMode3D();
    if (hdr) {
        post_.endScene();
        post_.present();
    } else {
        target_.present();
    }
}

} // namespace snooker::renderer
