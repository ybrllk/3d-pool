#include "app/renderer/post_process.hpp"

#include "app/renderer/grade.hpp"

#include <rlgl.h>

#include <algorithm>
#include <string>

namespace snooker::renderer {

namespace {

const char* kVS = R"GLSL(
#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
uniform mat4 mvp;
out vec2 uv;
void main() { uv = vertexTexCoord; gl_Position = mvp * vec4(vertexPosition, 1.0); }
)GLSL";

const char* kPrefilter = R"GLSL(
#version 330
in vec2 uv;
uniform sampler2D texture0;
uniform vec2 u_texel;
uniform float u_threshold;
out vec4 finalColor;
void main() {
    vec3 c = texture(texture0, uv + u_texel * vec2(-1, -1)).rgb + texture(texture0, uv + u_texel * vec2(1, -1)).rgb +
             texture(texture0, uv + u_texel * vec2(-1, 1)).rgb + texture(texture0, uv + u_texel * vec2(1, 1)).rgb;
    c *= 0.25;
    c = min(c, vec3(64.0)); // Guard against fireflies
    float br = max(c.r, max(c.g, c.b));
    float knee = u_threshold * 0.5;
    float soft = clamp(br - u_threshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 1e-4);
    float contrib = max(soft, br - u_threshold) / max(br, 1e-4);
    finalColor = vec4(c * contrib, 1.0);
}
)GLSL";

const char* kDown = R"GLSL(
#version 330
in vec2 uv;
uniform sampler2D texture0;
uniform vec2 u_texel;
out vec4 finalColor;
void main() {
    vec3 c = texture(texture0, uv).rgb * 4.0;
    c += texture(texture0, uv + u_texel * vec2(-1, -1)).rgb + texture(texture0, uv + u_texel * vec2(1, -1)).rgb +
         texture(texture0, uv + u_texel * vec2(-1, 1)).rgb + texture(texture0, uv + u_texel * vec2(1, 1)).rgb;
    finalColor = vec4(c / 8.0, 1.0);
}
)GLSL";

const char* kUp = R"GLSL(
#version 330
in vec2 uv;
uniform sampler2D texture0;
uniform vec2 u_texel;
out vec4 finalColor;
void main() {
    vec3 c = texture(texture0, uv).rgb * 4.0;
    c += (texture(texture0, uv + u_texel * vec2(-1, 0)).rgb + texture(texture0, uv + u_texel * vec2(1, 0)).rgb +
          texture(texture0, uv + u_texel * vec2(0, -1)).rgb + texture(texture0, uv + u_texel * vec2(0, 1)).rgb) * 2.0;
    c += texture(texture0, uv + u_texel * vec2(-1, -1)).rgb + texture(texture0, uv + u_texel * vec2(1, -1)).rgb +
         texture(texture0, uv + u_texel * vec2(-1, 1)).rgb + texture(texture0, uv + u_texel * vec2(1, 1)).rgb;
    finalColor = vec4(c / 16.0, 1.0);
}
)GLSL";

const char* kComposite = R"GLSL(
#version 330
in vec2 uv;
uniform sampler2D texture0;   // HDR scene
uniform sampler2D u_bloom;
uniform float u_bloomStrength;
uniform float u_time;
out vec4 finalColor;
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec3 aces(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
)GLSL";
const char* kCompositeMain = R"GLSL(
void main() {
    vec3 hdr = texture(texture0, uv).rgb + texture(u_bloom, uv).rgb * u_bloomStrength;
    vec3 c = aces(hdr);
    float vig = 1.0 - 0.28 * pow(length(uv - 0.5) * 1.25, 2.2);
    c = graded(pow(c * vig, vec3(1.0 / 2.2)));
    c += (hash12(gl_FragCoord.xy + fract(u_time) * 61.0) - 0.5) / 255.0;
    float luma = dot(c, vec3(0.299, 0.587, 0.114));
    finalColor = vec4(c, luma);
}
)GLSL";

const char* kFxaa = R"GLSL(
#version 330
in vec2 uv;
uniform sampler2D texture0;
uniform vec2 u_texel;
out vec4 finalColor;
void main() {
    vec4 cM = texture(texture0, uv);
    float lM = cM.a;
    float lNW = texture(texture0, uv + vec2(-1, -1) * u_texel).a;
    float lNE = texture(texture0, uv + vec2(1, -1) * u_texel).a;
    float lSW = texture(texture0, uv + vec2(-1, 1) * u_texel).a;
    float lSE = texture(texture0, uv + vec2(1, 1) * u_texel).a;
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), ((lNW + lSW) - (lNE + lSE)));
    float reduce = max((lNW + lNE + lSW + lSE) * 0.03125, 1.0 / 128.0);
    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * u_texel;
    vec3 a = 0.5 * (texture(texture0, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(texture0, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(texture0, uv - dir * 0.5).rgb + texture(texture0, uv + dir * 0.5).rgb);
    float lB = dot(b, vec3(0.299, 0.587, 0.114));
    finalColor = vec4((lB < lMin || lB > lMax) ? a : b, 1.0);
}
)GLSL";

RenderTexture2D makeTarget(int w, int h, int format, bool depth) {
    RenderTexture2D t{};
    t.id = rlLoadFramebuffer();
    if (t.id == 0) return t;
    rlEnableFramebuffer(t.id);
    t.texture.id = rlLoadTexture(nullptr, w, h, format, 1);
    t.texture.width = w;
    t.texture.height = h;
    t.texture.format = format;
    t.texture.mipmaps = 1;
    rlTextureParameters(t.texture.id, RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(t.texture.id, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(t.texture.id, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_CLAMP);
    rlTextureParameters(t.texture.id, RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_CLAMP);
    rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    if (depth) {
        t.depth.id = rlLoadTextureDepth(w, h, true);
        t.depth.width = w;
        t.depth.height = h;
        rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_RENDERBUFFER, 0);
    }
    const bool ok = rlFramebufferComplete(t.id);
    rlDisableFramebuffer();
    if (!ok) {
        rlUnloadFramebuffer(t.id);
        rlUnloadTexture(t.texture.id);
        return RenderTexture2D{};
    }
    return t;
}

void freeTarget(RenderTexture2D& t) {
    if (t.id == 0) return;
    rlUnloadTexture(t.texture.id);
    rlUnloadFramebuffer(t.id); // Also frees the depth renderbuffer
    t = RenderTexture2D{};
}

// Full-target quad sampling `src` (render textures are stored upside down).
void blit(const Texture2D& src, int w, int h) {
    DrawTexturePro(src, {0, 0, static_cast<float>(src.width), -static_cast<float>(src.height)},
                   {0, 0, static_cast<float>(w), static_cast<float>(h)}, {0, 0}, 0.0f, WHITE);
}

void setTexel(Shader& s, const Texture2D& src) {
    const Vector2 texel{1.0f / src.width, 1.0f / src.height};
    SetShaderValue(s, GetShaderLocation(s, "u_texel"), &texel, SHADER_UNIFORM_VEC2);
}

} // namespace

bool PostProcess::init(int width, int height) {
    shutdown();
    prefilter_ = LoadShaderFromMemory(kVS, kPrefilter);
    down_ = LoadShaderFromMemory(kVS, kDown);
    up_ = LoadShaderFromMemory(kVS, kUp);
    composite_ = LoadShaderFromMemory(kVS, (std::string(kComposite) + kGradeGlsl + kCompositeMain).c_str());
    fxaa_ = LoadShaderFromMemory(kVS, kFxaa);
    const unsigned def = rlGetShaderIdDefault();
    for (Shader* s : {&prefilter_, &down_, &up_, &composite_, &fxaa_}) {
        if (s->id == 0 || s->id == def) {
            shutdown();
            return false;
        }
    }
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    createTargets();
    ready_ = hdr_.id != 0 && ldr_.id != 0;
    if (!ready_) shutdown();
    return ready_;
}

void PostProcess::createTargets() {
    hdr_ = makeTarget(width_, height_, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, true);
    ldr_ = makeTarget(width_, height_, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, false);
    int w = width_, h = height_;
    for (auto& b : bloom_) {
        w = std::max(1, w / 2);
        h = std::max(1, h / 2);
        b = makeTarget(w, h, PIXELFORMAT_UNCOMPRESSED_R16G16B16A16, false);
    }
}

void PostProcess::destroyTargets() {
    freeTarget(hdr_);
    freeTarget(ldr_);
    for (auto& b : bloom_) freeTarget(b);
}

void PostProcess::shutdown() {
    destroyTargets();
    const unsigned def = rlGetShaderIdDefault();
    for (Shader* s : {&prefilter_, &down_, &up_, &composite_, &fxaa_}) {
        if (s->id != 0 && s->id != def) UnloadShader(*s);
        *s = Shader{};
    }
    ready_ = false;
}

void PostProcess::resize(int width, int height) {
    if (!ready_) return;
    width = std::max(1, width);
    height = std::max(1, height);
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    destroyTargets();
    createTargets();
}

void PostProcess::beginScene() {
    if (!ready_) return;
    BeginTextureMode(hdr_);
}

void PostProcess::endScene() {
    if (!ready_) return;
    EndTextureMode();
}

void PostProcess::present(float bloomStrength, float threshold) {
    if (!ready_) return;
    // 1) Prefilter into the first bloom level
    BeginTextureMode(bloom_[0]);
    ClearBackground(BLACK);
    BeginShaderMode(prefilter_);
    setTexel(prefilter_, hdr_.texture);
    SetShaderValue(prefilter_, GetShaderLocation(prefilter_, "u_threshold"), &threshold, SHADER_UNIFORM_FLOAT);
    blit(hdr_.texture, bloom_[0].texture.width, bloom_[0].texture.height);
    EndShaderMode();
    EndTextureMode();
    // 2) Downsample chain
    for (int i = 1; i < kLevels; ++i) {
        BeginTextureMode(bloom_[i]);
        ClearBackground(BLACK);
        BeginShaderMode(down_);
        setTexel(down_, bloom_[i - 1].texture);
        blit(bloom_[i - 1].texture, bloom_[i].texture.width, bloom_[i].texture.height);
        EndShaderMode();
        EndTextureMode();
    }
    // 3) Upsample, accumulating additively
    for (int i = kLevels - 1; i > 0; --i) {
        BeginTextureMode(bloom_[i - 1]);
        BeginBlendMode(BLEND_ADDITIVE);
        BeginShaderMode(up_);
        setTexel(up_, bloom_[i].texture);
        blit(bloom_[i].texture, bloom_[i - 1].texture.width, bloom_[i - 1].texture.height);
        EndShaderMode();
        EndBlendMode();
        EndTextureMode();
    }
    // 4) Composite + tonemap into LDR (luma in alpha for FXAA)
    BeginTextureMode(ldr_);
    ClearBackground(BLACK);
    BeginShaderMode(composite_);
    const float t = static_cast<float>(GetTime());
    SetShaderValue(composite_, GetShaderLocation(composite_, "u_bloomStrength"), &bloomStrength, SHADER_UNIFORM_FLOAT);
    SetShaderValue(composite_, GetShaderLocation(composite_, "u_time"), &t, SHADER_UNIFORM_FLOAT);
    SetShaderValueTexture(composite_, GetShaderLocation(composite_, "u_bloom"), bloom_[0].texture);
    rlDisableColorBlend();
    blit(hdr_.texture, width_, height_);
    rlDrawRenderBatchActive(); // Flush while blending is still off (blit is batched)
    rlEnableColorBlend();
    EndShaderMode();
    EndTextureMode();
    // 5) FXAA to the current framebuffer
    BeginShaderMode(fxaa_);
    setTexel(fxaa_, ldr_.texture);
    rlDisableColorBlend();
    blit(ldr_.texture, GetScreenWidth(), GetScreenHeight());
    rlDrawRenderBatchActive();
    rlEnableColorBlend();
    EndShaderMode();
}

} // namespace snooker::renderer
