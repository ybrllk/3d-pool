#include "app/renderer/club_shader.hpp"

namespace snooker::renderer {

namespace {
const char* kClubVertexShader = R"(
#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;

out vec3 fragPos;
out vec3 fragNormal;
out vec2 fragTexCoord;

void main() {
    vec4 worldPos = matModel * vec4(vertexPosition, 1.0);
    fragPos = worldPos.xyz;
    fragNormal = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    fragTexCoord = vertexTexCoord;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

// Potato-PC-friendly 3-pendant-lamp Blinn-Phong + subtle procedural wood/baize grain + brass gleam
const char* kClubFragmentShader = R"(
#version 330
in vec3 fragPos;
in vec3 fragNormal;
in vec2 fragTexCoord;

uniform vec3 viewPos;
uniform vec3 baseColor;
uniform float roughness;
uniform float metallic;
uniform int matType;

out vec4 finalColor;

// Cheap deterministic procedural wood / wool grain (zero texture fetches)
float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

void main() {
    vec3 N = normalize(fragNormal);
    vec3 V = normalize(viewPos - fragPos);

    vec3 albedo = baseColor;

    // Material-specific micro-detail
    if (matType == 1) {
        // Baize cushion wool: subtle directional shading (top lighter, side face richer)
        float grain = (hash21(floor(fragPos.xz * 260.0 + fragPos.y * 120.0)) - 0.5) * 0.04;
        albedo = clamp(albedo + vec3(grain * 0.4, grain, grain * 0.5), 0.0, 1.0);
    } else if (matType == 2) {
        // Varnished mahogany wood grain
        float ring = sin(fragPos.z * 22.0 + sin(fragPos.x * 16.0) * 1.4 + fragPos.y * 12.0);
        albedo *= (0.90 + 0.12 * ring);
    } else if (matType == 4) {
        // Ash cue shaft fine grain
        float grain = sin((fragPos.x + fragPos.z) * 55.0) * 0.05;
        albedo *= (1.0 + grain);
    }

    // Hemisphere ambient: warm overhead glow vs darker club floor bounce
    vec3 ambTop = vec3(0.28, 0.25, 0.20);
    vec3 ambBot = vec3(0.08, 0.07, 0.06);
    vec3 ambient = mix(ambBot, ambTop, N.y * 0.5 + 0.5) * albedo;

    // 3 classic overhead pendant lamps above the 12ft table
    vec3 lamps[3];
    lamps[0] = vec3(0.0, 1.15, -0.96);
    lamps[1] = vec3(0.0, 1.15,  0.00);
    lamps[2] = vec3(0.0, 1.15, +0.96);
    vec3 lampCol = vec3(1.00, 0.93, 0.78);

    float specPow = mix(96.0, 10.0, clamp(roughness, 0.05, 1.0));
    vec3 specTint = mix(vec3(1.0), albedo * 1.25, metallic);

    vec3 diffuseSum = vec3(0.0);
    vec3 specSum = vec3(0.0);

    for (int i = 0; i < 3; ++i) {
        vec3 toL = lamps[i] - fragPos;
        float dist2 = dot(toL, toL);
        vec3 L = toL * inversesqrt(max(dist2, 0.001));
        // Soft spotlight cone downward from pendant shades so table glows brightly & walls stay cozy
        float downSpot = smoothstep(-0.15, 0.65, -L.y);
        float atten = (0.35 + 0.95 * downSpot) / (1.0 + 0.28 * dist2);

        float ndl = max(dot(N, L), 0.0);
        diffuseSum += albedo * lampCol * ndl * atten * (1.0 - 0.55 * metallic) * 0.78;

        vec3 H = normalize(L + V);
        float spec = pow(max(dot(N, H), 0.0), specPow);
        float specStrength = mix(0.65, 0.06, roughness) + metallic * 0.55;
        specSum += specTint * lampCol * spec * specStrength * atten;
    }

    // Subtle rim/fresnel on varnished wood and brass
    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 4.0);
    vec3 rim = vec3(0.26, 0.22, 0.16) * fresnel * (1.0 - roughness) * 0.45;

    vec3 col = ambient + diffuseSum + specSum + rim;

    // Gentle distance falloff into warm dark club ambiance beyond the table
    float distFromCenter = length(fragPos.xz);
    float roomFade = smoothstep(2.4, 5.8, distFromCenter);
    col = mix(col, col * 0.48 + vec3(0.03, 0.02, 0.015), roomFade * 0.55);

    // Filmic tone curve so highlights stay rich without clipping
    col = col / (col + vec3(0.78)) * 1.42;
    finalColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)";
} // namespace

void ClubLitShader::init() {
    if (initialized_) return;
    shader_ = LoadShaderFromMemory(kClubVertexShader, kClubFragmentShader);
    locViewPos_   = GetShaderLocation(shader_, "viewPos");
    locBaseColor_ = GetShaderLocation(shader_, "baseColor");
    locRoughness_ = GetShaderLocation(shader_, "roughness");
    locMetallic_  = GetShaderLocation(shader_, "metallic");
    locMatType_   = GetShaderLocation(shader_, "matType");
    initialized_ = true;
}

void ClubLitShader::shutdown() {
    if (!initialized_) return;
    UnloadShader(shader_);
    initialized_ = false;
}

void ClubLitShader::beginFrame(const Camera3D& camera) const {
    if (!initialized_) return;
    float vp[3] = {camera.position.x, camera.position.y, camera.position.z};
    SetShaderValue(shader_, locViewPos_, vp, SHADER_UNIFORM_VEC3);
}

void ClubLitShader::setMaterial(Color baseColor, float roughness, float metallic, int materialType) const {
    if (!initialized_) return;
    float col[3] = {baseColor.r / 255.0f, baseColor.g / 255.0f, baseColor.b / 255.0f};
    SetShaderValue(shader_, locBaseColor_, col, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader_, locRoughness_, &roughness, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, locMetallic_, &metallic, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, locMatType_, &materialType, SHADER_UNIFORM_INT);
}

} // namespace snooker::renderer
