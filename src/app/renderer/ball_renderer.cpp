#include "app/renderer/ball_renderer.hpp"

#include "app/renderer/procedural_textures.hpp"

#include <raymath.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace snooker::renderer {

namespace {
constexpr std::array<Color, 8> kSnookerColors{{{248, 246, 240, 255}, {176, 16, 22, 255}, {242, 200, 28, 255}, {18, 118, 58, 255},
                                  {104, 58, 26, 255},   {24, 70, 170, 255}, {232, 122, 150, 255}, {16, 16, 18, 255}}};
} // namespace

Mesh genBallSphere(int rings, int slices) {
    Mesh m{};
    const int vc = (rings + 1) * (slices + 1);
    m.vertexCount = vc;
    m.triangleCount = rings * slices * 2;
    m.vertices = static_cast<float*>(MemAlloc(vc * 3 * sizeof(float)));
    m.normals = static_cast<float*>(MemAlloc(vc * 3 * sizeof(float)));
    m.texcoords = static_cast<float*>(MemAlloc(vc * 2 * sizeof(float)));
    m.indices = static_cast<unsigned short*>(MemAlloc(m.triangleCount * 3 * sizeof(unsigned short)));
    int k = 0;
    for (int i = 0; i <= rings; ++i) {
        const float v = static_cast<float>(i) / rings;
        for (int j = 0; j <= slices; ++j) {
            const float u = static_cast<float>(j) / slices;
            const Vector3 d = proctex::directionFromUV(u, v);
            m.vertices[k * 3 + 0] = d.x;
            m.vertices[k * 3 + 1] = d.y;
            m.vertices[k * 3 + 2] = d.z;
            m.normals[k * 3 + 0] = d.x;
            m.normals[k * 3 + 1] = d.y;
            m.normals[k * 3 + 2] = d.z;
            m.texcoords[k * 2 + 0] = u;
            m.texcoords[k * 2 + 1] = v;
            ++k;
        }
    }
    int t = 0;
    for (int i = 0; i < rings; ++i) {
        for (int j = 0; j < slices; ++j) {
            const auto a = static_cast<unsigned short>(i * (slices + 1) + j);
            const auto b = static_cast<unsigned short>((i + 1) * (slices + 1) + j);
            const auto c = static_cast<unsigned short>((i + 1) * (slices + 1) + j + 1);
            const auto d = static_cast<unsigned short>(i * (slices + 1) + j + 1);
            m.indices[t++] = a; m.indices[t++] = c; m.indices[t++] = b; // outward (CCW)
            m.indices[t++] = a; m.indices[t++] = d; m.indices[t++] = c;
        }
    }
    UploadMesh(&m, false);
    return m;
}

void BallRenderer::init(PbrShader& shader, int quality) {
    shutdown();
    finest_ = std::clamp(quality, 0, static_cast<int>(kBallRings.size()) - 1);
    for (std::size_t i = 0; i <= static_cast<std::size_t>(finest_); ++i) spheres_[i] = genBallSphere(kBallRings[i], kBallRings[i] * 2);
    material_ = shader.material();
    const int texW = quality >= 2 ? 1024 : 512;
    cue_ = proctex::upload(proctex::cueBall(texW));
    for (int n = 1; n <= 15; ++n) pool_[n] = proctex::upload(proctex::poolBall(n, texW));
    for (int c = 1; c < 8; ++c) snooker_[c] = proctex::upload(proctex::plainBall(kSnookerColors[static_cast<std::size_t>(c)], 64));
    loaded_ = true;
}

void BallRenderer::shutdown() {
    if (!loaded_) return;
    for (Mesh& m : spheres_) {
        if (m.vertexCount > 0) UnloadMesh(m);
        m = Mesh{};
    }
    material_.maps[MATERIAL_MAP_DIFFUSE].texture = Texture2D{};
    material_.shader = Shader{};
    RL_FREE(material_.maps);
    UnloadTexture(cue_);
    for (int n = 1; n <= 15; ++n) UnloadTexture(pool_[n]);
    for (int c = 1; c < 8; ++c) UnloadTexture(snooker_[c]);
    loaded_ = false;
}

Texture2D BallRenderer::textureFor(const BallState& b) const {
    if (b.id == kCueBallId || b.group == BallGroup::Cue) return cue_;
    switch (b.group) {
        case BallGroup::Solid:
        case BallGroup::Stripe:
        case BallGroup::Eight:
        case BallGroup::Nine:
            if (b.number >= 1 && b.number <= 15) return pool_[b.number];
            break;
        default: break;
    }
    const int c = static_cast<int>(b.color);
    return (c >= 1 && c < 8) ? snooker_[c] : cue_;
}

int BallRenderer::collectOccluders(const TableState& table, double radius, Vector4* out, int maxCount) {
    int n = 0;
    for (const auto& b : table.balls) {
        if (n >= maxCount) break;
        if (!b.inTable || b.pocketed) continue;
        out[n++] = Vector4{static_cast<float>(b.pos.x), static_cast<float>(b.pos.y), static_cast<float>(b.pos.z),
                           static_cast<float>(radius)};
    }
    return n;
}

int BallRenderer::collectColors(const TableState& table, Vector3* out, int maxCount) {
    int n = 0;
    const auto linear = [](unsigned char v) { return std::pow(static_cast<float>(v) / 255.0f, 2.2f); };
    for (const auto& b : table.balls) {
        if (n >= maxCount) break;
        if (!b.inTable || b.pocketed) continue;
        Color c{240, 236, 224, 255};
        const bool numbered = b.group == BallGroup::Solid || b.group == BallGroup::Stripe || b.group == BallGroup::Eight || b.group == BallGroup::Nine;
        const auto tone = static_cast<std::size_t>(b.color);
        if (numbered && b.id != kCueBallId) c = proctex::poolBallColor(b.number);
        else if (b.id != kCueBallId && tone >= 1 && tone < kSnookerColors.size()) c = kSnookerColors[tone];
        out[n++] = Vector3{linear(c.r), linear(c.g), linear(c.b)};
    }
    return n;
}

void BallRenderer::draw(PbrShader& shader, const TableState& table, double radius, const Camera3D& cam, float height) const {
    if (!loaded_) return;
    shader.setModel(ShadingModel::Ball);
    shader.setSurfaceOverride(true, 0.07f, 0.0f);
    shader.setClearcoat(0.0f);
    Material mat = material_;
    const float R = static_cast<float>(radius);
    const float pixels = 0.5f * height / std::tan(0.5f * cam.fovy * DEG2RAD) * R; // Its radius on the screen, a metre away
    for (const auto& b : table.balls) {
        if (!b.inTable) continue;
        if (b.pocketed && (b.dropAnim >= 1.0 || b.pos.y < -0.16)) continue;
        mat.maps[MATERIAL_MAP_DIFFUSE].texture = textureFor(b);
        const Quaternion q{static_cast<float>(b.orientation.x), static_cast<float>(b.orientation.y),
                           static_cast<float>(b.orientation.z), static_cast<float>(b.orientation.w)};
        const Matrix xf = MatrixMultiply(MatrixMultiply(MatrixScale(R, R, R), QuaternionToMatrix(q)),
                                         MatrixTranslate(static_cast<float>(b.pos.x), static_cast<float>(b.pos.y),
                                                         static_cast<float>(b.pos.z)));
        const Vector3 at{static_cast<float>(b.pos.x), static_cast<float>(b.pos.y), static_cast<float>(b.pos.z)};
        const int detail = ballDetail(pixels / std::max(Vector3Distance(cam.position, at), R), finest_);
        DrawMesh(spheres_[static_cast<std::size_t>(detail)], mat, xf);
    }
    shader.setSurfaceOverride(false);
}

} // namespace snooker::renderer
