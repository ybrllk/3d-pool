#include "app/renderer/cue_renderer.hpp"

#include "app/cues/cue_art.hpp"
#include "app/cues/cue_shape.hpp"
#include "app/renderer/mesh_builder.hpp"
#include "app/renderer/procedural_textures.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace snooker::renderer {

namespace {

using cues::Part;
using cues::Type;

// The break cue shares the playing cue's picture.
Type kindOf(Type t) { return t == Type::Break ? Type::Play : t; }

// The parts of a cue between `from` and `to` with a picture round them: across it from one to the other, down it once round.
// (cues::pictureRow).
void wrap(MeshBuilder& mb, std::span<const Part> parts, float from, float to, int segments) {
    const auto down = [](float v) { return static_cast<float>(cues::pictureRow(v)); };
    const Surface s{WHITE, 0.3f, 0.0f};
    for (const Part& p : parts) {
        const float y0 = static_cast<float>(p.from), y1 = static_cast<float>(p.to), r0 = static_cast<float>(p.r0), r1 = static_cast<float>(p.r1);
        if (y0 < from || y1 > to) continue;
        const float u0 = (y0 - from) / (to - from), u1 = (y1 - from) / (to - from);
        const Vector2 slope = Vector2Normalize({y1 - y0, r0 - r1}); // Out, and along
        for (int k = 0; k < segments; ++k) {
            const float v0 = static_cast<float>(k) / static_cast<float>(segments), v1 = static_cast<float>(k + 1) / static_cast<float>(segments);
            const auto at = [&](float v, float r, float y) { return Vector3{std::cos(v * 2.0f * PI) * r, y, std::sin(v * 2.0f * PI) * r}; };
            const auto normal = [&](float v) { return Vector3{std::cos(v * 2.0f * PI) * slope.x, slope.y, std::sin(v * 2.0f * PI) * slope.x}; };
            const Vector2 a{u0, down(v0)}, b{u1, down(v0)}, c{u1, down(v1)}, d{u0, down(v1)};
            mb.triangle(at(v0, r0, y0), at(v0, r1, y1), at(v1, r1, y1), normal(v0), normal(v0), normal(v1), a, b, c, s);
            mb.triangle(at(v0, r0, y0), at(v1, r1, y1), at(v1, r0, y0), normal(v0), normal(v1), normal(v1), a, c, d, s);
        }
    }
}

Texture2D upload(const cues::Picture& p) {
    Image img = GenImageColor(p.w, p.h, BLANK);
    std::copy(p.rgba.begin(), p.rgba.end(), static_cast<unsigned char*>(img.data));
    return proctex::upload(img);
}

bool done(const std::future<cues::Picture>& p) { return p.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }

std::size_t bytesOf(const Texture2D& t) { // With its smaller copies
    std::size_t n = 0;
    for (int w = t.width, h = t.height, i = 0; i < t.mipmaps; ++i, w = std::max(1, w / 2), h = std::max(1, h / 2))
        n += static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4;
    return n;
}

// The cue's own axis runs from the tip along +Y; `right` is its X.
Matrix placed(Vector3 tip, Vector3 right, Vector3 back) {
    const Vector3 z = Vector3CrossProduct(right, back);
    Matrix m{};
    m.m0 = right.x; m.m1 = right.y; m.m2 = right.z;
    m.m4 = back.x;  m.m5 = back.y;  m.m6 = back.z;
    m.m8 = z.x;     m.m9 = z.y;     m.m10 = z.z;
    m.m12 = tip.x;  m.m13 = tip.y;  m.m14 = tip.z;
    m.m15 = 1.0f;
    return m;
}

void ribbon(Vector3 a, Vector3 b, float halfW, Color c) {
    const Vector3 d = Vector3Subtract(b, a);
    const float len = Vector3Length(d);
    if (len < 1e-5f) return;
    const Vector3 side = Vector3Scale(Vector3Normalize(Vector3CrossProduct(d, {0, 1, 0})), halfW);
    const Vector3 a0 = Vector3Subtract(a, side), a1 = Vector3Add(a, side);
    const Vector3 b0 = Vector3Subtract(b, side), b1 = Vector3Add(b, side);
    DrawTriangle3D(a0, b1, b0, c);
    DrawTriangle3D(a0, a1, b1, c);
    DrawTriangle3D(a0, b0, b1, c); // both windings: visible from any camera
    DrawTriangle3D(a0, b1, a1, c);
}

void dashedRibbon(Vector3 a, Vector3 b, float halfW, float dash, Color c) {
    const float len = Vector3Distance(a, b);
    const Vector3 dir = Vector3Normalize(Vector3Subtract(b, a));
    for (float t = 0.0f; t < len; t += dash * 2.0f) {
        ribbon(Vector3Add(a, Vector3Scale(dir, t)), Vector3Add(a, Vector3Scale(dir, std::min(len, t + dash))), halfW, c);
    }
}

} // namespace

const std::array<unsigned int, cues::kStyles>& CueViews::of(Type type) {
    auto& views = views_[static_cast<std::size_t>(kindOf(type))];
    auto& coming = coming_[static_cast<std::size_t>(kindOf(type))];
    int painting = 0;
    for (int i = 0; i < cues::kStyles; ++i) {
        Texture2D& t = views[static_cast<std::size_t>(i)];
        auto& next = coming[static_cast<std::size_t>(i)];
        if (t.id == 0 && !next.valid() && (wait_ || painting < 4)) next = std::async(std::launch::async, [i, kind = kindOf(type)] { return cues::sideView(i, kind, 512); });
        if (next.valid() && (wait_ || done(next))) t = upload(next.get());
        painting += next.valid();
        ids_[static_cast<std::size_t>(i)] = t.id;
    }
    return ids_;
}

void CueViews::shutdown() {
    for (auto& kind : coming_)
        for (auto& next : kind) next = {}; // Waits for one that is being painted
    for (auto& kind : views_)
        for (Texture2D& t : kind) {
            if (t.id != 0) UnloadTexture(t);
            t = Texture2D{};
        }
}

void CueRenderer::init(PbrShader& shader, int quality) {
    if (loaded_ && quality == quality_) { // Another table: the same cues
        material_.shader = shader.shader();
        return;
    }
    shutdown();
    quality_ = quality;
    const int seg = quality >= 2 ? 32 : 16;
    const Surface chalk{{58, 96, 158, 255}, 0.95f, 0.0f}, hard{{216, 203, 168, 255}, 0.55f, 0.0f};
    const Surface ivory{{238, 232, 216, 255}, 0.28f, 0.0f}, brass{{210, 169, 72, 255}, 0.26f, 1.0f};
    const Surface maple{{228, 199, 153, 255}, 0.32f, 0.0f}, rubber{{9, 9, 9, 255}, 0.4f, 0.0f};
    for (int t = 0; t < cues::kTypes; ++t) {
        const Type type = static_cast<Type>(t);
        const auto parts = cues::parts(type);
        const bool snooker = type == Type::Snooker;
        Shape& shape = shapes_[static_cast<std::size_t>(t)];
        MeshBuilder plain, wood, handle, ash, front;
        const auto disc = [&](float r0, float r1, float y, const Surface& s) { plain.lathe({0, 0, 0}, {{r0, y}, {r1, y}}, seg, s); };
        float shaft0 = 0.0f, shaft1 = 0.0f;
        for (const Part& p : parts) {
            const Surface* s = nullptr;
            MeshBuilder& mesh = p.what == Part::What::Ferrule || p.what == Part::What::Shaft ? wood : plain;
            switch (p.what) {
                case Part::What::Tip: s = type == Type::Break ? &hard : &chalk; break;
                case Part::What::Ferrule: s = snooker ? &brass : &ivory; break;
                case Part::What::Rubber: s = &rubber; break;
                case Part::What::Handle: break;
                case Part::What::Shaft:
                    if (shaft1 == 0.0f) shaft0 = static_cast<float>(p.from);
                    shaft1 = static_cast<float>(p.to);
                    if (!snooker) s = &maple;
                    break;
            }
            const float y0 = static_cast<float>(p.from), y1 = static_cast<float>(p.to), r0 = static_cast<float>(p.r0), r1 = static_cast<float>(p.r1);
            if (s) mesh.lathe({0, 0, 0}, {{r0, y0}, {r1, y1}}, seg, *s);
        }
        disc(0.0f, static_cast<float>(parts.front().r0), 0.0f, type == Type::Break ? hard : chalk);
        disc(static_cast<float>(parts.back().r1), 0.0f, static_cast<float>(cues::length(type)), rubber);
        wrap(handle, parts, static_cast<float>(cues::handleStart(type)), static_cast<float>(cues::handleEnd(type)), seg);
        wrap(front, parts, static_cast<float>(parts.front().to), static_cast<float>(cues::handleStart(type)), seg);
        shape.plain = plain.upload();
        shape.handle = handle.upload();
        shape.wood = wood.upload();
        shape.front = front.upload();
        if (snooker) {
            wrap(ash, parts, shaft0, shaft1, seg);
            shape.ash = ash.upload();
        }
    }
    pictureWidth_ = quality >= 2 ? 2048 : 1024;
    ash_ = upload(cues::paintAsh(pictureWidth_ / 2));
    material_ = LoadMaterialDefault();
    material_.shader = shader.shader();
    loaded_ = true;
    setCues({});
}

void CueRenderer::shutdown() {
    if (!loaded_) return;
    for (Shape& s : shapes_) {
        for (const Mesh& m : {s.plain, s.handle, s.wood, s.ash, s.front})
            if (m.vertexCount > 0) UnloadMesh(m);
        s = Shape{};
    }
    for (Skin& s : skins_) unload(s);
    skins_.clear();
    dropped_.clear(); // Waits for them
    UnloadTexture(ash_);
    ash_ = Texture2D{};
    material_.shader = Shader{};
    RL_FREE(material_.maps);
    loaded_ = false;
}

void CueRenderer::unload(Skin& s) {
    for (auto* next : {&s.coming, &s.comingFront})
        if (next->valid()) dropped_.push_back(std::move(*next));
    if (s.picture.id != 0) UnloadTexture(s.picture);
    if (s.front.id != 0) UnloadTexture(s.front);
    s = Skin{};
}

void CueRenderer::setCues(std::span<const cues::Choice> wanted) {
    if (!loaded_) return;
    std::vector<Skin> next;
    const auto keep = [&](int style, Type kind) {
        const auto same = [&](const Skin& s) { return s.style == style && s.kind == kind; };
        if (std::any_of(next.begin(), next.end(), same)) return;
        if (const auto had = std::find_if(skins_.begin(), skins_.end(), same); had != skins_.end()) {
            next.push_back(std::move(*had));
            skins_.erase(had);
        } else {
            Skin& s = next.emplace_back();
            s.style = style, s.kind = kind;
            s.coming = std::async(std::launch::async, [style, kind, w = pictureWidth_] { return cues::paintHandle(style, kind, w); });
            if (cues::ownFront(style)) s.comingFront = std::async(std::launch::async, [style, kind, w = pictureWidth_] { return cues::paintFront(style, kind, w); });
        }
    };
    for (const Type kind : {Type::Play, Type::Jump, Type::Snooker}) keep(0, kind);
    for (const cues::Choice& c : wanted) keep(c.style, kindOf(c.type));
    for (Skin& s : skins_) unload(s);
    skins_ = std::move(next);
    poll();
}

void CueRenderer::poll() {
    std::erase_if(dropped_, [](const std::future<cues::Picture>& p) { return done(p); });
    for (Skin& s : skins_) {
        const bool now = wait_ || s.style == 0;
        if (!s.coming.valid() || (!now && !(done(s.coming) && (!s.comingFront.valid() || done(s.comingFront))))) continue;
        s.picture = upload(s.coming.get()); // Handle and shaft at once
        if (s.comingFront.valid()) s.front = upload(s.comingFront.get());
        if (!now) return; // One a frame
    }
}

const CueRenderer::Skin* CueRenderer::skin(int style, Type type) const {
    for (const Skin& s : skins_)
        if (s.style == style && s.kind == kindOf(type) && s.picture.id != 0) return &s;
    return nullptr;
}

bool CueRenderer::ready(const cues::Choice& cue) const { return loaded_ && skin(cue.style, cue.type) != nullptr; }

std::size_t CueRenderer::bytes() const {
    std::size_t n = bytesOf(ash_);
    for (const Skin& s : skins_) n += bytesOf(s.picture) + (s.front.id != 0 ? bytesOf(s.front) : 0);
    return n;
}

void CueRenderer::draw(PbrShader& shader, const cues::Choice& cue, const Matrix& at) const {
    const Shape& shape = shapes_[static_cast<std::size_t>(cue.type)];
    const Skin* own = skin(cue.style, cue.type);
    if (!own) own = skin(0, cue.type);
    Texture2D& picture = material_.maps[MATERIAL_MAP_DIFFUSE].texture;
    const Texture2D none = picture;
    shader.setSurfaceOverride(false);
    shader.setClearcoat(0.0f); // Chalk and rubber do not shine
    shader.setModel(ShadingModel::Standard);
    const bool front = own && own->front.id != 0;
    DrawMesh(shape.plain, material_, at);
    shader.setClearcoat(0.6f, 0.08f);
    if (!front) DrawMesh(shape.wood, material_, at);
    shader.setModel(ShadingModel::Cue);
    if (own) {
        picture = own->picture;
        DrawMesh(shape.handle, material_, at);
    }
    if (front) {
        picture = own->front;
        DrawMesh(shape.front, material_, at);
    } else if (shape.ash.vertexCount > 0) {
        picture = ash_;
        DrawMesh(shape.ash, material_, at);
    }
    picture = none;
    shader.setModel(ShadingModel::Standard);
    shader.setClearcoat(0.0f);
}

void CueRenderer::drawAt(PbrShader& shader, const cues::Choice& cue, Vector3 tip, Vector3 butt, float turn) const {
    if (!loaded_) return;
    const Vector3 back = Vector3Normalize(Vector3Subtract(butt, tip));
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(back, {0.0f, 1.0f, 0.0f}));
    draw(shader, cue, placed(tip, Vector3RotateByAxisAngle(right, back, turn), back));
}

void CueRenderer::drawCue(PbrShader& shader, const Vec3& cueBallPos, double ballRadius, const CuePose& pose) const {
    if (!loaded_) return;
    const float yaw = static_cast<float>(pose.aimYaw);
    const float elev = static_cast<float>(pose.elevationDeg) * DEG2RAD;
    const Vector3 aimFlat{std::sin(yaw), 0.0f, -std::cos(yaw)};
    const Vector3 up{0, 1, 0};
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(aimFlat, up));
    // Cue axis points forward (toward the ball) and down by the elevation angle.
    const Vector3 fwd = Vector3Normalize(Vector3Subtract(Vector3Scale(aimFlat, std::cos(elev)), Vector3Scale(up, std::sin(elev))));
    const Vector3 up2 = Vector3CrossProduct(right, fwd);
    const float R = static_cast<float>(ballRadius);
    const float ox = std::clamp(static_cast<float>(pose.tipOffsetX), -0.8f, 0.8f);
    const float oy = std::clamp(static_cast<float>(pose.tipOffsetY), -0.8f, 0.8f);
    const float depth = std::sqrt(std::max(0.0f, 1.0f - ox * ox - oy * oy));
    const Vector3 C{static_cast<float>(cueBallPos.x), static_cast<float>(cueBallPos.y), static_cast<float>(cueBallPos.z)};
    const Vector3 contact = Vector3Add(C, Vector3Add(Vector3Scale(fwd, -R * depth),
                                                     Vector3Add(Vector3Scale(right, ox * R), Vector3Scale(up2, oy * R))));
    const float gap = 0.006f + static_cast<float>(std::max(0.0, pose.pullBack));
    const Vector3 tip = Vector3Subtract(contact, Vector3Scale(fwd, gap));
    draw(shader, pose.choice, placed(tip, right, Vector3Negate(fwd)));
}

void CueRenderer::drawAimAssist(const AimPreview& p, double aimYaw, double ballRadius, AimAssist mode, Color tint) {
    if (mode == AimAssist::Off) return;
    const float y = 0.0015f;
    const float R = static_cast<float>(ballRadius);
    const Vector3 start{static_cast<float>(p.cueStart.x), y, static_cast<float>(p.cueStart.z)};
    const Vector3 dir{std::sin(static_cast<float>(aimYaw)), 0.0f, -std::cos(static_cast<float>(aimYaw))};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    if (mode == AimAssist::Short) {
        dashedRibbon(Vector3Add(start, Vector3Scale(dir, R * 1.1f)), Vector3Add(start, Vector3Scale(dir, 0.42f)), 0.0012f,
                     0.02f, tint);
        rlDrawRenderBatchActive(); // Batched geometry must flush while the depth mask is off
    rlEnableDepthMask();
        return;
    }
    const Vector3 ghost{static_cast<float>(p.ghostCenter.x), y, static_cast<float>(p.ghostCenter.z)};
    ribbon(Vector3Add(start, Vector3Scale(dir, R * 1.05f)), Vector3Subtract(ghost, Vector3Scale(dir, R)), 0.0011f, tint);
    if (p.hitBall) {
        // Ghost ball outline + translucent body
        DrawCircle3D({ghost.x, y, ghost.z}, R, {1, 0, 0}, 90.0f, tint);
        DrawSphereEx({ghost.x, R, ghost.z}, R * 0.995f, 10, 14, Color{255, 255, 255, 38});
        const Vector3 obj{ghost.x + static_cast<float>(p.objectTargetDir.x) * 2.0f * R, y,
                          ghost.z + static_cast<float>(p.objectTargetDir.z) * 2.0f * R};
        const Vector3 objEnd = Vector3Add(obj, Vector3Scale({static_cast<float>(p.objectTargetDir.x), 0,
                                                             static_cast<float>(p.objectTargetDir.z)}, 0.32f));
        ribbon(obj, objEnd, 0.0011f, Color{255, 214, 90, tint.a});
        const Vector3 tanEnd = Vector3Add(ghost, Vector3Scale({static_cast<float>(p.cueTangentDir.x), 0,
                                                               static_cast<float>(p.cueTangentDir.z)}, 0.20f));
        dashedRibbon(ghost, tanEnd, 0.0009f, 0.012f, Color{170, 220, 255, static_cast<unsigned char>(tint.a * 0.8f)});
    } else {
        DrawCircle3D({ghost.x, y, ghost.z}, R, {1, 0, 0}, 90.0f, Color{tint.r, tint.g, tint.b, 120});
    }
    rlDrawRenderBatchActive(); // Batched geometry must flush while the depth mask is off
    rlEnableDepthMask();
}

void CueRenderer::drawGroundRing(const Vec3& pos, double radius, Color color) {
    const Vector3 c{static_cast<float>(pos.x), 0.0012f, static_cast<float>(pos.z)};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (int i = 0; i < 3; ++i) DrawCircle3D(c, static_cast<float>(radius) * (1.08f + 0.04f * i), {1, 0, 0}, 90.0f, color);
    rlDrawRenderBatchActive(); // Batched geometry must flush while the depth mask is off
    rlEnableDepthMask();
}

void CueRenderer::drawBreakBox(float halfX, float z0, float z1) {
    constexpr float y = 0.0010f, w = 0.006f; // m: line width
    const float midZ = 0.5f * (z0 + z1), len = z1 - z0;
    const Color line{255, 206, 96, 230};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    DrawPlane({0.0f, y, midZ}, {2.0f * halfX, len}, Color{255, 206, 96, 34});
    DrawPlane({0.0f, y + 0.0003f, z0}, {2.0f * halfX + w, w}, line);
    DrawPlane({-halfX, y + 0.0003f, midZ}, {w, len}, line);
    DrawPlane({+halfX, y + 0.0003f, midZ}, {w, len}, line);
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

void CueRenderer::drawTargetCircle(const Vec3& centre, float radius) {
    constexpr int kSides = 72;
    constexpr float kStep = 6.2831853f / static_cast<float>(kSides);
    const float x = static_cast<float>(centre.x), z = static_cast<float>(centre.z), y = 0.0010f;
    const auto ring = [&](float inner, float outer, float h, Color col) {
        for (int i = 0; i < kSides; ++i) {
            const float a = kStep * static_cast<float>(i), b = kStep * static_cast<float>(i + 1);
            const Vector3 ia{x + inner * std::sin(a), h, z + inner * std::cos(a)}, ib{x + inner * std::sin(b), h, z + inner * std::cos(b)};
            const Vector3 oa{x + outer * std::sin(a), h, z + outer * std::cos(a)}, ob{x + outer * std::sin(b), h, z + outer * std::cos(b)};
            DrawTriangle3D(ia, oa, ob, col);
            DrawTriangle3D(ia, ob, ib, col);
        }
    };
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    ring(0.0f, radius, y, Color{248, 165, 27, 62});
    ring(radius - 0.004f, radius + 0.003f, y + 0.0003f, Color{248, 165, 27, 235});
    ring(0.0f, 0.006f, y + 0.0003f, Color{248, 165, 27, 235});
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}

void CueRenderer::drawPocketCall(const Vec3& mouth, float radius, float t) {
    const float pulse = 0.5f + 0.5f * std::sin(t * 4.0f);
    const Vector3 c{static_cast<float>(mouth.x), static_cast<float>(mouth.y) + 0.0015f, static_cast<float>(mouth.z)};
    const Color gold{255, 206, 96, static_cast<unsigned char>(170 + 70 * pulse)};
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (int i = 0; i < 3; ++i)
        DrawCircle3D(c, radius * (1.0f + 0.05f * i + 0.08f * pulse), {1, 0, 0}, 90.0f, gold);
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    // Downward marker hovering over the pocket
    const float bob = 0.012f * std::sin(t * 3.0f);
    const Vector3 tip{c.x, c.y + 0.11f + bob, c.z};
    const Vector3 top{c.x, c.y + 0.17f + bob, c.z};
    DrawCylinderEx(tip, top, 0.0f, 0.022f, 16, Color{255, 206, 96, 235});
    DrawCylinderWiresEx(tip, top, 0.0f, 0.022f, 16, Color{120, 84, 20, 200});
}

} // namespace snooker::renderer
