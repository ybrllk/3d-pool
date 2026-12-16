#include "app/renderer/ball_renderer.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace snooker::renderer {

namespace {
const char* kBallVertexShader = R"(
#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;

out vec3 fragPos;
out vec3 fragNormal;
out vec3 localPos;

void main() {
    vec4 worldPos = matModel * vec4(vertexPosition, 1.0);
    fragPos = worldPos.xyz;
    fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    localPos = vertexPosition;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

// Lightweight phenolic resin shader: 3 warm overhead pendant reflections + green baize bounce + subtle fresnel
const char* kBallFragmentShader = R"(
#version 330
in vec3 fragPos;
in vec3 fragNormal;
in vec3 localPos;

uniform vec3 viewPos;
uniform vec3 ballColor;
uniform float highlightGlow;

out vec4 finalColor;

void main() {
    vec3 N = normalize(fragNormal);
    vec3 V = normalize(viewPos - fragPos);

    // Subtle orientation sheen cue on cue ball / colored balls so 3D spin is visually readable
    float microPole = smoothstep(0.92, 0.99, abs(normalize(localPos).y));
    vec3 baseCol = mix(ballColor, ballColor * 0.94 + vec3(0.03), microPole * 0.35);

    // Hemisphere ambient: warm overhead canopy from above, subtle green baize bounce from below
    vec3 skyAmb = vec3(0.42, 0.39, 0.34);
    vec3 feltBounce = vec3(0.09, 0.22, 0.12);
    vec3 ambient = mix(feltBounce, skyAmb, N.y * 0.5 + 0.5) * baseCol;

    vec3 diffuseSum = vec3(0.0);
    vec3 specSum = vec3(0.0);

    // 3 classic overhead pendant lamps along Z = {-0.96, 0.0, +0.96}, Y = 1.18
    vec3 lamps[3];
    lamps[0] = vec3(0.0, 1.18, -0.96);
    lamps[1] = vec3(0.0, 1.18,  0.00);
    lamps[2] = vec3(0.0, 1.18, +0.96);
    vec3 lampCol = vec3(1.00, 0.95, 0.85);

    for (int i = 0; i < 3; ++i) {
        vec3 toL = lamps[i] - fragPos;
        float dist2 = dot(toL, toL);
        vec3 L = toL * inversesqrt(max(dist2, 0.001));
        float atten = 1.30 / (1.0 + 0.30 * dist2);

        float ndl = max(dot(N, L), 0.0);
        diffuseSum += baseCol * lampCol * ndl * atten * 0.66;

        // Sharp phenolic resin specular highlight (Blinn-Phong)
        vec3 H = normalize(L + V);
        float specSharp = pow(max(dot(N, H), 0.0), 120.0);
        float specBroad = pow(max(dot(N, H), 0.0), 24.0);
        specSum += lampCol * (specSharp * 0.95 + specBroad * 0.18) * atten;
    }

    // Subtle grazing Fresnel reflection of warm club room
    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 3.2);
    vec3 fresnelCol = vec3(0.32, 0.29, 0.23) * fresnel * 0.45;

    vec3 col = ambient + diffuseSum + specSum + fresnelCol;
    col += vec3(0.25, 0.22, 0.08) * highlightGlow;

    // Crisp filmic rolloff so ivory white stays luminous and reds stay rich
    col = col / (col + vec3(0.68)) * 1.48;
    finalColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)";
} // namespace

Color BallRenderer::colorForBall(BallColor c) {
    switch (c) {
        case BallColor::Cue:    return Color{242, 238, 224, 255}; // Warm Aramith ivory white
        case BallColor::Red:    return Color{178, 18, 22, 255};   // Deep crimson tournament red
        case BallColor::Yellow: return Color{232, 188, 18, 255};
        case BallColor::Green:  return Color{16, 118, 48, 255};
        case BallColor::Brown:  return Color{118, 62, 24, 255};
        case BallColor::Blue:   return Color{22, 74, 178, 255};
        case BallColor::Pink:   return Color{232, 118, 146, 255};
        case BallColor::Black:  return Color{18, 18, 22, 255};
    }
    return WHITE;
}

void BallRenderer::init(double ballRadius) {
    if (initialized_) return;
    radius_ = ballRadius;

    sphereLow_  = LoadModelFromMesh(GenMeshSphere(static_cast<float>(ballRadius), 12, 12));
    sphereHigh_ = LoadModelFromMesh(GenMeshSphere(static_cast<float>(ballRadius), 24, 24));

    ballShader_ = LoadShaderFromMemory(kBallVertexShader, kBallFragmentShader);
    locViewPos_   = GetShaderLocation(ballShader_, "viewPos");
    locBallColor_ = GetShaderLocation(ballShader_, "ballColor");
    locHighlight_ = GetShaderLocation(ballShader_, "highlightGlow");

    sphereLow_.materials[0].shader = ballShader_;
    sphereHigh_.materials[0].shader = ballShader_;

    createShadowTexture();
    initialized_ = true;
}

void BallRenderer::shutdown() {
    if (!initialized_) return;
    UnloadModel(sphereLow_);
    UnloadModel(sphereHigh_);
    UnloadShader(ballShader_);
    UnloadTexture(shadowDecal_);
    initialized_ = false;
}

void BallRenderer::createShadowTexture() {
    const int size = 64;
    std::vector<uint8_t> pixels(static_cast<size_t>(size) * size * 4);
    for (int y = 0; y < size; ++y) {
        float fy = (static_cast<float>(y) + 0.5f) / size * 2.0f - 1.0f;
        for (int x = 0; x < size; ++x) {
            float fx = (static_cast<float>(x) + 0.5f) / size * 2.0f - 1.0f;
            float r = std::sqrt(fx * fx + fy * fy);
            float alpha = std::clamp(1.0f - r, 0.0f, 1.0f);
            alpha = alpha * alpha * 0.62f;
            size_t idx = (static_cast<size_t>(y) * size + x) * 4;
            pixels[idx + 0] = 6;
            pixels[idx + 1] = 18;
            pixels[idx + 2] = 9;
            pixels[idx + 3] = static_cast<uint8_t>(alpha * 255.0f);
        }
    }

    Image img{};
    img.data = pixels.data();
    img.width = size;
    img.height = size;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    shadowDecal_ = LoadTextureFromImage(img);
    SetTextureFilter(shadowDecal_, TEXTURE_FILTER_BILINEAR);
}

void BallRenderer::draw(const TableState& state, const Camera3D& camera,
                        int highlightBallId, const app::AppSettings& settings) const {
    if (!initialized_) return;

    const float viewPos[3] = {camera.position.x, camera.position.y, camera.position.z};
    SetShaderValue(ballShader_, locViewPos_, viewPos, SHADER_UNIFORM_VEC3);

    // 1. Soft analytical contact shadows directly under resting balls (zero real-time shadow maps!)
    const float shHalf = static_cast<float>(radius_ * 1.45);
    rlDisableDepthMask();
    rlSetTexture(shadowDecal_.id);
    rlBegin(RL_QUADS);
    for (const auto& b : state.balls) {
        if (!b.inTable) continue;
        if (b.pocketed && b.dropAnim >= 0.35) continue;
        float fade = b.pocketed ? static_cast<float>(1.0 - b.dropAnim / 0.35) : 1.0f;
        uint8_t a = static_cast<uint8_t>(std::clamp(fade, 0.0f, 1.0f) * 255.0f);
        float cx = static_cast<float>(b.pos.x);
        float cz = static_cast<float>(b.pos.z);
        float cy = 0.0012f;

        rlColor4ub(255, 255, 255, a);
        rlTexCoord2f(0.0f, 0.0f); rlVertex3f(cx - shHalf, cy, cz - shHalf);
        rlTexCoord2f(0.0f, 1.0f); rlVertex3f(cx - shHalf, cy, cz + shHalf);
        rlTexCoord2f(1.0f, 1.0f); rlVertex3f(cx + shHalf, cy, cz + shHalf);
        rlTexCoord2f(1.0f, 0.0f); rlVertex3f(cx + shHalf, cy, cz - shHalf);
    }
    rlEnd();
    rlSetTexture(0);
    rlEnableDepthMask();

    // 2. Render phenolic balls using orientation quaternion
    Model model = (settings.quality == app::GraphicsQuality::Low) ? sphereLow_ : sphereHigh_;

    for (const auto& b : state.balls) {
        if (!b.inTable) continue;
        if (b.pocketed && b.dropAnim >= 1.0) continue;

        Color c = colorForBall(b.color);
        float colVec[3] = {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f};
        SetShaderValue(ballShader_, locBallColor_, colVec, SHADER_UNIFORM_VEC3);

        float hl = (b.id == highlightBallId) ? 1.0f : 0.0f;
        SetShaderValue(ballShader_, locHighlight_, &hl, SHADER_UNIFORM_FLOAT);

        Quaternion q{
            static_cast<float>(b.orientation.x),
            static_cast<float>(b.orientation.y),
            static_cast<float>(b.orientation.z),
            static_cast<float>(b.orientation.w)
        };
        Matrix rot = QuaternionToMatrix(q);
        Matrix trans = MatrixTranslate(
            static_cast<float>(b.pos.x),
            static_cast<float>(b.pos.y),
            static_cast<float>(b.pos.z)
        );
        model.transform = MatrixMultiply(rot, trans);
        DrawModel(model, {0.0f, 0.0f, 0.0f}, 1.0f, WHITE);
    }
}

} // namespace snooker::renderer
