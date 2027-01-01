#include "app/renderer/pbr_shader.hpp"

#include "app/renderer/grade.hpp"
#include "app/renderer/procedural_textures.hpp"

#include <raymath.h>
#include <rlgl.h>

#include <algorithm>
#include <string>
#include <string_view>

namespace snooker::renderer {

namespace {

const char* kVertexShader = R"GLSL(
#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec2 vertexTexCoord2;
in vec3 vertexNormal;
in vec4 vertexColor;

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;

out vec3 fragPos;
out vec3 fragNormal;
out vec2 fragUV;
out vec2 fragPBR;
out vec4 fragColor;

void main() {
    vec4 wp = matModel * vec4(vertexPosition, 1.0);
    fragPos = wp.xyz;
    fragNormal = normalize(mat3(matNormal) * vertexNormal);
    fragUV = vertexTexCoord;
    fragPBR = vertexTexCoord2;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)GLSL";

// What every fragment shader here starts with: from light to what the screen shows.
const char* kDisplay = R"GLSL(
uniform float u_exposure;
uniform int u_tonemap;       // 0: left as light, 1: for the screen, 2: with the last touch of colour
uniform vec2 u_resolution;
uniform float u_time;

vec3 toLinear(vec3 c) { return pow(c, vec3(2.2)); }

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
vec3 tonemapACES(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}
vec3 toDisplay(vec3 color) {
    color *= u_exposure;
    if (u_tonemap < 1) return color;
    color = tonemapACES(color);
    vec2 uv = gl_FragCoord.xy / max(u_resolution, vec2(1.0));
    float vig = 1.0 - 0.28 * pow(length(uv - 0.5) * 1.25, 2.2);
    color *= vig;
    color = pow(color, vec3(1.0 / 2.2));
    if (u_tonemap > 1) color = graded(color);
    return color + (hash12(gl_FragCoord.xy + fract(u_time) * 61.0) - 0.5) / 255.0; // dither
}
)GLSL";

// Sheer pictures: light and shadow lying over the room. They need no lighting of their own.
const char* kSheerShader = R"GLSL(
in vec2 fragUV;
in vec4 fragColor;
uniform sampler2D texture0;
uniform vec3 u_emissive;
out vec4 finalColor;

void main() {
    vec4 tex = texture(texture0, fragUV) * fragColor;
    finalColor = vec4(toDisplay(u_emissive * toLinear(tex.rgb)), tex.a);
}
)GLSL";

const char* kFragmentShader = R"GLSL(
in vec3 fragPos;
in vec3 fragNormal;
in vec2 fragUV;
in vec2 fragPBR;
in vec4 fragColor;

uniform sampler2D texture0;
uniform vec4 colDiffuse;

uniform vec3 viewPos;
uniform int u_model;
uniform vec3 u_override;      // x: enabled, y: roughness, z: metallic
uniform vec2 u_clearcoat;     // x: amount, y: roughness
uniform vec2 u_stored;        // x = 1: fragColor is light, not colour: how open to the room, share of the lamp, share of lit cloth. y: relief in the picture's alpha (m)
uniform vec3 u_emissive;

uniform vec3 u_lightCenter;
uniform vec2 u_lightHalf;
uniform vec3 u_lightRadiance;
uniform vec3 u_ambTop;
uniform vec3 u_ambBottom;
uniform vec3 u_fillDir;
uniform vec3 u_fillColor;
uniform int u_quality;

uniform vec4 u_balls[24];
uniform int u_ballCount;
uniform vec3 u_ballColor[24];
uniform int u_lamp;          // 0 panel, 1 three shades, 2 ring, 3 two tubes
uniform int u_mirrors;
uniform vec4 u_glows[8];     // Lights in the hall: xyz, size
uniform vec3 u_glowColor[8];
uniform int u_glowCount;

uniform vec4 u_table;         // halfWidth, halfLength, cushionDepth, railOuter
uniform vec3 u_clothColor;
uniform int u_clothEight;    // A faint 8 in the middle
uniform float u_around;      // How much of its light the hall keeps, away from the table
uniform vec4 u_room;          // half width, half length, floor, height; 0: not a part of the room
uniform vec4 u_railTop;       // rail top albedo (linear rgb), w = 1: polished wood, 0: plain
uniform vec4 u_railCaps;      // metal pocket castings on the rail top: x = corner reach, y = waist half-length (0 = none), z = how dark; w = radius of round corners (0 = square)
uniform int u_markMode;
uniform float u_lineZ;
uniform float u_dRadius;
uniform vec3 u_spots[8];
uniform int u_spotCount;
uniform vec3 u_pockets[6];
uniform vec4 u_cueTip;       // The cue over the table: xyz, radius (0: none)
uniform vec4 u_cueButt;

out vec4 finalColor;

const float PI = 3.14159265359;
const float HALL = 2.6;

float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x),
               mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}

// ---------------------------------------------------------------- BRDF
float D_GGX(float NoH, float a) {
    float a2 = a * a;
    float d = NoH * NoH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}
float V_SmithJoint(float NoV, float NoL, float a) {
    float a2 = a * a;
    float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / max(gv + gl, 1e-5);
}
float pow5(float x) { float x2 = x * x; return x2 * x2 * x; }
vec3 F_Schlick(vec3 f0, float u) { return f0 + (vec3(clamp(50.0 * max(f0.r, max(f0.g, f0.b)), 0.0, 1.0)) - f0) * pow5(1.0 - u); } // What hardly shines does not at a glance either
vec3 envBRDFApprox(vec3 f0, float rough, float NoV) {
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = rough * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    vec2 AB = vec2(-1.04, 1.04) * a004 + r.zw;
    return f0 * AB.x + AB.y;
}

// ---------------------------------------------------------------- Canopy area light
// One edge of the form factor: cross(a, b) * angle / sin(angle) / (2 pi). The rational fit is
// within 2e-6 of acos() and much cheaper on integrated graphics.
vec3 edgeIntegral(vec3 a, vec3 b) {
    float x = dot(a, b), y = abs(x);
    float v = (0.8543985 + (0.4965155 + 0.0145206 * y) * y) / (3.4175940 + (4.1616724 + y) * y);
    return cross(a, b) * (x > 0.0 ? v : 0.5 * inversesqrt(max(1.0 - x * x, 1e-7)) - v);
}
// Lambert irradiance factor of the rectangular canopy (polygon form factor * pi).
float rectIrradiance(vec3 P, vec3 N) {
    vec3 c = u_lightCenter;
    vec3 p0 = vec3(c.x - u_lightHalf.x, c.y, c.z - u_lightHalf.y) - P;
    vec3 p1 = vec3(c.x + u_lightHalf.x, c.y, c.z - u_lightHalf.y) - P;
    vec3 p2 = vec3(c.x + u_lightHalf.x, c.y, c.z + u_lightHalf.y) - P;
    vec3 p3 = vec3(c.x - u_lightHalf.x, c.y, c.z + u_lightHalf.y) - P;
    if (p0.y <= 0.0) return 0.0; // Point above the canopy plane
    vec3 v0 = normalize(p0), v1 = normalize(p1), v2 = normalize(p2), v3 = normalize(p3);
    float s = dot(edgeIntegral(v0, v1) + edgeIntegral(v1, v2) + edgeIntegral(v2, v3) + edgeIntegral(v3, v0), N);
    // Corners wind clockwise as seen from below, so the sum is negative for lit surfaces.
    return max(0.0, -s * PI);
}

// Representative point on the canopy for specular (reflection ray clamped to the rectangle).
vec3 rectSpecPoint(vec3 P, vec3 R) {
    vec3 c = u_lightCenter;
    vec3 hit;
    if (R.y > 1e-4) hit = P + R * ((c.y - P.y) / R.y);
    else hit = vec3(P.x + R.x * 4.0, c.y, P.z + R.z * 4.0);
    vec2 local = clamp(hit.xz - c.xz, -u_lightHalf, u_lightHalf);
    return vec3(c.x + local.x, c.y, c.z + local.y);
}

// ---------------------------------------------------------------- Ball occlusion
float sphSoftShadow(vec3 ro, vec3 rd, vec4 sph, float k) {
    vec3 oc = ro - sph.xyz;
    float b = dot(oc, rd);
    float c = dot(oc, oc) - sph.w * sph.w;
    float h = b * b - c;
    float d = sqrt(max(0.0, sph.w * sph.w - h)) - sph.w;
    float t = -b - sqrt(max(h, 0.0));
    return (t < 0.0) ? 1.0 : smoothstep(0.0, 1.0, 2.5 * k * d / t);
}
float sphOcclusion(vec3 pos, vec3 nor, vec4 sph) {
    vec3 r = sph.xyz - pos;
    float l = length(r);
    return clamp(dot(nor, r) * (sph.w * sph.w) / (l * l * l), 0.0, 1.0);
}
void ballOcclusion(vec3 P, vec3 N, out float shadow, out float ao) {
    shadow = 1.0;
    ao = 1.0;
    // Balls only shade what lies near the playing surface: skip the loop for the room, legs,
    // apron and canopy (most of the screen), which would otherwise test every ball per pixel.
    if (u_ballCount == 0 || P.y > 0.30 || P.y < -0.06 ||
        abs(P.x) > u_table.x + u_table.w + 0.05 || abs(P.z) > u_table.y + u_table.w + 0.05) return;
    if (u_quality == 0) {
        // Low: contact darkening only
        for (int i = 0; i < u_ballCount; ++i) {
            vec4 s = u_balls[i];
            vec2 d = P.xz - s.xz;
            if (dot(d, d) > 16.0 * s.w * s.w) continue;
            ao *= 1.0 - 0.85 * sphOcclusion(P, N, s);
        }
        return;
    }
    // Shadow rays toward the canopy: centre only on Medium, a 2x2 pattern on High/Ultra
    // so balls cast the wide, soft penumbra a large area light really gives.
    vec3 c = u_lightCenter;
    vec2 h = u_lightHalf * 0.5;
    vec3 L0 = normalize(c - P);
    vec3 L1 = normalize(c + vec3(-h.x, 0.0, -h.y) - P);
    vec3 L2 = normalize(c + vec3(h.x, 0.0, -h.y) - P);
    vec3 L3 = normalize(c + vec3(h.x, 0.0, h.y) - P);
    vec3 L4 = normalize(c + vec3(-h.x, 0.0, h.y) - P);
    float s1 = 1.0, s2 = 1.0, s3 = 1.0, s4 = 1.0;
    for (int i = 0; i < u_ballCount; ++i) {
        vec4 s = u_balls[i];
        vec2 d = P.xz - s.xz;
        float r2 = dot(d, d);
        if (r2 > 64.0 * s.w * s.w) continue;
        ao *= 1.0 - sphOcclusion(P, N, s);
        if (u_quality >= 2) {
            s1 *= sphSoftShadow(P, L1, s, 2.0);
            s2 *= sphSoftShadow(P, L2, s, 2.0);
            s3 *= sphSoftShadow(P, L3, s, 2.0);
            s4 *= sphSoftShadow(P, L4, s, 2.0);
        } else {
            shadow *= sphSoftShadow(P, L0, s, 1.6);
        }
    }
    if (u_quality >= 2) shadow = 0.25 * (s1 + s2 + s3 + s4);
}

// How much of the lamp the cue leaves to be seen from P. On the face of the lamp it is a band, wide where the cue is near:
// its share of that face takes one sum, where rays to points of the lamp would take many and still leave stripes.
float cueShadow(vec3 P) {
    if (u_cueTip.w <= 0.0) return 1.0;
    vec3 a = u_cueTip.xyz - P, along = u_cueButt.xyz - u_cueTip.xyz;
    float H = u_lightCenter.y - P.y, rise = max(along.y, 1e-4);
    along.y = rise; // Never quite level
    float s0 = clamp((0.002 - a.y) / rise, 0.0, 1.0), s1 = clamp((0.9 * H - a.y) / rise, 0.0, 1.0); // What is above P and below the lamp
    if (s1 <= s0) return 1.0;
    vec3 A = a + along * s0, B = a + along * s1;
    vec2 centre = u_lightCenter.xz - P.xz, p = A.xz * H / A.y - centre, t = B.xz * H / B.y - centre - p;
    float len = length(t);
    t /= max(len, 1e-5);
    vec2 n = vec2(-t.y, t.x), h = u_lightHalf * 0.75;
    float across = dot(abs(n), h), wide = dot(abs(t), h), off = dot(p, n), from = dot(p, t);
    float u = clamp(-from / max(len, 1e-5), 0.0, 1.0); // Where it passes the middle of the lamp
    float s = u * A.y / mix(B.y, A.y, u);
    float half_ = mix(u_cueTip.w, u_cueButt.w, mix(s0, s1, s)) * H / mix(A.y, B.y, s);
    float share = smoothstep(-1.0, 1.0, (off + half_) / across) - smoothstep(-1.0, 1.0, (off - half_) / across);
    return 1.0 - share * (smoothstep(-1.0, 1.0, (from + len) / wide) - smoothstep(-1.0, 1.0, from / wide));
}

// Turns the surface by a height (m) that is not in its shape.
vec3 relief(vec3 P, vec3 N, float height) {
    vec3 px = dFdx(P), py = dFdy(P), r1 = cross(py, N), r2 = cross(N, px);
    float det = dot(px, r1);
    vec3 slope = sign(det) * (dFdx(height) * r1 + dFdy(height) * r2) / max(abs(det), 1e-12);
    return normalize(N - slope / max(1.0, length(slope) * 4.0)); // At most a quarter: steeper only glitters
}

// ---------------------------------------------------------------- The room
// The lights of the hall: soft on what is matte, streaks on what is polished.
vec3 hallGlow(vec3 P, vec3 N, vec3 V, vec3 diffuseColor, vec3 f0, float a) {
    vec3 col = vec3(0.0), matte = diffuseColor / PI;
    float facing = dot(N, V), NoV = clamp(facing, 1e-4, 1.0);
    bool inTheWay = P.y > -0.02 && abs(P.x) < u_table.x + u_table.w && abs(P.z) < u_table.y + u_table.w; // The table is
    bool shiny = u_quality > 0 && a < 0.36;
    for (int i = 0; i < u_glowCount; ++i) {
        vec3 D = u_glows[i].xyz - P;
        float d2 = dot(D, D), size = u_glows[i].w;
        vec3 L = D * inversesqrt(max(d2, 1e-6));
        float NoL = dot(N, L);
        float fall = 1.0 / (d2 + size * size);
        if (inTheWay) fall *= smoothstep(-0.02, 0.10, L.y);
        vec3 seen = matte * max(0.0, NoL * 0.8 + 0.2);
        if (shiny && NoL > 0.0) {
            // With H half way between L and V: its angles to both and to N, without working out H
            float half2 = max(0.5 + 0.5 * dot(L, V), 1e-5); // (V.H) squared
            float both = max(NoL + facing, 0.0), NoH2 = min(both * both / (4.0 * half2), 1.0);
            float aP = clamp(a + 0.5 * size * sqrt(fall), 0.0, 1.0), a2 = aP * aP;
            float d = NoH2 * (a2 - 1.0) + 1.0;
            seen += a * a / (PI * d * d) * V_SmithJoint(NoV, NoL, aP) * F_Schlick(f0, sqrt(half2)) * NoL;
        }
        col += seen * u_glowColor[i] * fall;
    }
    return col;
}

// How much of the lamp's face is lit at q, in its half sizes. `soft` blurs its edges.
float lampFace(vec2 q, float soft) {
    vec2 h = u_lightHalf, m = q * h;
    vec2 e = h - abs(m);
    float inside = min(e.x, e.y);
    if (u_lamp == 1) {
        float d = 1e3;
        for (int i = -1; i <= 1; ++i) d = min(d, length(m - vec2(0.0, float(i) * h.y * 0.66)) - 0.23);
        return smoothstep(soft, -soft, d);
    }
    if (u_lamp == 2) return smoothstep(-soft, soft, inside) * smoothstep(0.17 + soft, 0.17 - soft, inside);
    if (u_lamp == 3) return smoothstep(-soft, soft, 0.05 - abs(abs(m.x) - h.x * 0.62)) * smoothstep(-soft, soft, e.y);
    float bars = smoothstep(0.012, 0.012 + soft, abs(m.x)) * smoothstep(0.012, 0.012 + soft, abs(m.y));
    return smoothstep(-soft, soft, inside) * mix(1.0, bars, 0.6);
}

float g_glare = 1.0; // How bright the lamp's own picture is
float g_cloth = -1.0; // How much lit cloth P sees, where that was worked out beforehand

// What a polished thing at P shows in direction R: the lamp, the cloth, the other balls, the hall.
// `blur` spreads the lamp, in metres for each metre away: a satin finish has no hard picture of it.
vec3 mirrored(vec3 P, vec3 R, vec4 self, float blur) {
    vec3 seen = mix(u_ambBottom, u_ambTop * 1.6, smoothstep(-0.2, 0.6, R.y));
    for (int i = 0; i < u_glowCount; ++i) {
        vec3 D = u_glows[i].xyz - P;
        float d = length(D), size = u_glows[i].w;
        float off = length(cross(D / d, R)) * d / size;
        if (dot(D, R) > 0.0) seen += u_glowColor[i] * exp(-off * off * 1.5) / (0.6 + size * 3.0);
    }
    float cut = 1e6;
    if (R.y < -0.001 && (g_cloth < 0.0 || P.y > 0.0)) { // Under the model's rails there is no cloth to see
        float t = P.y / -R.y;
        vec2 q = abs(P.xz + R.xz * t);
        if (q.x < u_table.x && q.y < u_table.y) {
            float close = 0.0; // Dark where it stands
            close = clamp(length(R.xz) * t / max(self.w, 0.01), 0.0, 1.0);
            seen = u_clothColor * u_lightRadiance * 0.62 * mix(0.35, 1.0, close);
            cut = t;
        } else if (q.x < u_table.x + u_table.w && q.y < u_table.y + u_table.w) {
            seen = (q.x < u_table.x + u_table.z && q.y < u_table.y + u_table.z ? u_clothColor * 0.4 : u_railTop.rgb) * u_lightRadiance;
        }
    }
    if (u_quality >= 2) {
        for (int i = 0; i < u_ballCount; ++i) {
            vec4 s = u_balls[i];
            vec3 oc = P - s.xyz;
            if (dot(oc, oc) < s.w * s.w * 1.21) continue; // Itself
            float b = dot(oc, R), h = b * b - dot(oc, oc) + s.w * s.w;
            if (h < 0.0 || b > 0.0) continue;
            float t = -b - sqrt(h);
            if (t < 0.0 || t > cut) continue;
            cut = t;
            vec3 n = (oc + R * t) / s.w;
            seen = u_ballColor[i] * u_lightRadiance * (0.12 + 0.50 * max(n.y, 0.0)) + u_clothColor * u_lightRadiance * 0.12 * max(-n.y, 0.0);
        }
    }
    if (R.y > 0.02 && cut > 1e5) {
        float t = (u_lightCenter.y - P.y) / R.y;
        vec2 q = (P.xz + R.xz * t - u_lightCenter.xz) / u_lightHalf;
        if (max(abs(q.x), abs(q.y)) < 1.5 + 2.0 * blur) seen += u_lightRadiance * (u_lamp == 0 ? 2.6 : 4.2) * g_glare * lampFace(q, 0.02 + (g_glare < 1.0 ? 0.05 : 0.012 + blur) * t) * (blur > 0.0 ? 0.045 : 1.0);
    }
    return seen;
}

// What the hall's lights look like in a surface of the table model: a wide soft one high in each corner, a dim warm ceiling and
// the carpet. The corners are alike, so one is enough.
float hall() { return clamp(dot(u_ambTop, vec3(1.0)), 0.25, 0.40) * HALL; } // Dark rooms leave the gold brown, bright ones turn it white
vec3 hallSeen(vec3 R, float rough) {
    float narrow = mix(60.0, 3.0, clamp(rough * 1.6, 0.0, 1.0));
    float box = exp((dot(vec3(abs(R.x), R.y, abs(R.z)), vec3(0.690, 0.330, 0.644)) - 1.0) * narrow);
    float low = exp((dot(normalize(vec2(length(R.xz), R.y)), vec2(0.985, 0.174)) - 1.0) * narrow * 1.5); // A line of lit wall all round
    vec3 far = R.y < 0.0 ? mix(vec3(0.050, 0.034, 0.024), vec3(0.090, 0.050, 0.036), -R.y) : mix(vec3(0.070, 0.056, 0.042), vec3(0.030, 0.027, 0.024), R.y);
    return far + vec3(1.00, 0.88, 0.72) * box * (0.9 + 1.1 / (0.35 + rough)) + vec3(0.62, 0.42, 0.24) * low * 0.35;
}

vec3 g_glow = vec3(0.0); // What the hall's lamps add, before anything is in their way
float g_turn = 0.0; // How far the surface turns within a pixel: nothing on a flat one

// ---------------------------------------------------------------- Lighting
vec3 headOn(vec3 albedo, float metal, float cc) { // What it mirrors seen straight on
    return mix(vec3(g_cloth >= 0.0 && cc > 0.5 ? 0.003 : 0.04), albedo, metal); // Under a deep polish the wood itself hardly shines
}

vec3 shadeSurface(vec3 albedo, float rough, float metal, float cc, float ccRough,
                  vec3 P, vec3 N, vec3 V, float shadow, float ao) {
    rough = clamp(rough, 0.03, 1.0);
    float a = rough * rough;
    float NoV = clamp(dot(N, V), 1e-4, 1.0);
    vec3 f0 = headOn(albedo, metal, cc);
    vec3 diffuseColor = albedo * (1.0 - metal);

    // Diffuse: exact polygon irradiance near the table; a point-source estimate further away,
    // where the canopy subtends a small angle and the exact four-edge integral is wasted work.
    vec2 outside = max(abs(P.xz) - (u_table.xy + vec2(u_table.w)), vec2(0.0));
    float away = dot(outside, outside);
    bool far = away > 0.36; // > 0.6 m beyond the cabinet
    float E = 0.0;
    bool lampSeen = shadow > 0.002; // Under the table there is nothing to work out
    if (far && lampSeen) {
        vec3 Lc = u_lightCenter - P;
        float d2 = max(dot(Lc, Lc), 1e-4);
        vec3 Ld = Lc * inversesqrt(d2);
        E = Ld.y > 0.0 ? 4.0 * u_lightHalf.x * u_lightHalf.y * Ld.y * max(dot(N, Ld), 0.0) / d2 : 0.0;
    }
    if (away < 2.56 && lampSeen) E = mix(rectIrradiance(P, N), E, far ? smoothstep(0.36, 2.56, away) : 0.0); // No edge where they meet
    vec3 col = diffuseColor / PI * u_lightRadiance * E * shadow;
    float matt = rough > 0.55 && cc <= 0.0 ? smoothstep(0.04, 0.36, away) : 0.0;
    vec3 dull = vec3(0.0);
    if (matt > 0.0) {
        // Matte room surfaces: diffuse canopy + fill + ambient is all that is visible
        dull = col;
        vec3 Lf0 = normalize(u_fillDir);
        dull += diffuseColor / PI * u_fillColor * clamp((dot(N, Lf0) + 0.35) / 1.35, 0.0, 1.0) * ao;
        dull += diffuseColor * mix(u_ambBottom, u_ambTop, N.y * 0.5 + 0.5) * ao;
        dull += g_glow * ao;
        if (matt >= 1.0) return dull;
    }
    bool mirror = u_mirrors == 1 && u_quality > 0 && !far && metal < 0.5 && (u_model == 2 || (cc > 0.5 && ccRough < 0.12));

    // Specular: representative point, energy normalised (Karis)
    vec3 R = reflect(-V, N);
    vec3 Lp = rectSpecPoint(P, R);
    vec3 Lv = Lp - P;
    float dist = length(Lv);
    vec3 L = Lv / max(dist, 1e-4);
    float NoL = dot(N, L);
    if (lampSeen && NoL > 0.0 && L.y > 0.0 && !(mirror && u_model == 2)) {
        vec3 H = normalize(L + V);
        float NoH = clamp(dot(N, H), 0.0, 1.0);
        float VoH = clamp(dot(V, H), 0.0, 1.0);
        float srcR = 0.5 * min(u_lightHalf.x, u_lightHalf.y);
        float aP = clamp(a + srcR / (2.0 * dist), 0.0, 1.0);
        float norm = (a / aP) * (a / aP);
        float area = 4.0 * u_lightHalf.x * u_lightHalf.y;
        float cosLight = clamp(L.y, 0.0, 1.0);
        vec3 Eptl = u_lightRadiance * area * cosLight / (dist * dist) * NoL;
        vec3 F = F_Schlick(f0, VoH);
        vec3 spec = D_GGX(NoH, aP) * V_SmithJoint(NoV, NoL, aP) * F * norm;
        // Clearcoat lobe (fixed IOR 1.5)
        vec3 ccSpec = vec3(0.0);
        float ccAtten = 1.0;
        if (cc > 0.0 && !mirror) {
            float ca = max(ccRough * ccRough, 0.0009);
            float caP = clamp(ca + srcR / (2.0 * dist), 0.0, 1.0);
            float Fc = 0.04 + 0.96 * pow5(1.0 - VoH);
            ccSpec = vec3(D_GGX(NoH, caP) * V_SmithJoint(NoV, NoL, caP) * Fc * (ca / caP) * (ca / caP)) * cc;
            ccAtten = 1.0 - Fc * cc;
        }
        col = col * ccAtten + (spec * ccAtten + ccSpec) * Eptl * shadow;
    }

    // Hall fill: soft wrapped directional light from the arena rig (keeps the cabinet readable)
    {
        vec3 Lf = normalize(u_fillDir);
        float NoLf = dot(N, Lf);
        float wrap = clamp((NoLf + 0.35) / 1.35, 0.0, 1.0);
        col += diffuseColor / PI * u_fillColor * wrap * ao;
        if (NoLf > 0.0 && u_quality > 0) {
            vec3 Hf = normalize(Lf + V);
            float af = max(a, 0.12);
            col += D_GGX(clamp(dot(N, Hf), 0.0, 1.0), af) * V_SmithJoint(NoV, NoLf, af) *
                   F_Schlick(f0, clamp(dot(V, Hf), 0.0, 1.0)) * u_fillColor * NoLf * ao * 0.6;
        }
    }
    // Green bounce from the lit cloth onto whatever sits just above it (balls, cue, cushion noses)
    if (g_cloth >= 0.0) {
        // Blue light on blue wool would come out violet: some of the hall is mixed in
        float blue = clamp(1.0 - u_clothColor.g / max(u_clothColor.b, 1e-4), 0.0, 1.0);
        vec3 bounce = mix(u_clothColor, vec3(dot(u_clothColor, vec3(1.0 / 3.0))), min(1.2 * blue, 1.0));
        col += diffuseColor * bounce * u_lightRadiance * 0.5 * g_cloth;
    } else if (P.y > -0.005 && P.y < 0.30 && abs(P.x) < u_table.x + 0.05 && abs(P.z) < u_table.y + 0.05) {
        float facing = max(-N.y, 0.0) * 0.75 + 0.25 * (1.0 - abs(N.y));
        float fade = 1.0 - smoothstep(0.05, 0.30, P.y);
        if (u_mirrors == 1) facing = 0.9 * (0.5 - 0.5 * N.y); // The share of the cloth it sees
        col += diffuseColor * u_clothColor * u_lightRadiance * (u_mirrors == 1 ? 0.5 : 0.32) * facing * fade * ao;
    }

    // Ambient arena: hemisphere diffuse + split-sum specular of a dim room
    vec3 amb = mix(u_ambBottom, u_ambTop, N.y * 0.5 + 0.5);
    col += diffuseColor * amb * ao;
    col += g_glow * ao;
    if (mirror) {
        vec4 self = vec4(0.0);
        if (u_model == 2) self.w = u_ballCount > 0 ? u_balls[0].w : 0.028;
        float F = 0.045 + 0.955 * pow5(1.0 - NoV);
        if (g_cloth >= 0.0) { // The model: lit from the hall as well
            F = min(F, 0.16); // Seen along the rail from behind the cue the wood stays red, not the pale of the room
            float side = max(dot(vec3(abs(N.x), N.y, abs(N.z)), vec3(0.690, 0.330, 0.644)), 0.0);
            col += diffuseColor * vec3(1.00, 0.88, 0.74) * side * ao * hall();
            col += hallSeen(R, 0.12) * hall() * F * ao * cc * 0.3;
        }
        return col + mirrored(P, R, self, ccRough > 0.08 && u_model != 2 ? 0.30 : 0.0) * F * mix(0.75, 1.0, ao) * (u_model == 2 ? 1.0 : cc);
    }
    if (g_cloth >= 0.0 && u_quality > 0) {
        float side = max(dot(vec3(abs(N.x), N.y, abs(N.z)), vec3(0.690, 0.330, 0.644)), 0.0);
        col += diffuseColor * vec3(1.00, 0.88, 0.74) * side * ao * hall();
        float thin = smoothstep(0.15, 0.8, g_turn); // A gold line a pixel or two wide would glitter: it shows the average of all round it
        vec3 around = mix(hallSeen(R, rough), vec3(0.34, 0.29, 0.23), thin);
        col += around * hall() * envBRDFApprox(f0, rough, NoV) * mix(ao, 1.0, 0.25 + 0.5 * thin);
        return cc > 0.0 ? col + hallSeen(R, 0.12) * 0.5 * hall() * (0.04 + 0.96 * pow5(1.0 - NoV)) * cc * ao : col;
    }
    vec3 envR = mix(u_ambBottom, u_ambTop * 1.6, smoothstep(-0.2, 0.6, R.y));
    col += envR * envBRDFApprox(f0, rough, NoV) * ao;
    if (cc > 0.0) col += envR * (0.04 + 0.96 * pow5(1.0 - NoV)) * cc * ao;
    return mix(col, dull, matt); // No edge on the carpet
}

// Napped tournament wool: wrapped diffuse + sheen, very low specular.
vec3 shadeCloth(vec3 albedo, vec3 P, vec3 N, vec3 V, float shadow, float ao) {
    float NoV = clamp(dot(N, V), 1e-4, 1.0);
    float E = rectIrradiance(P, N);
    vec3 col = albedo / PI * u_lightRadiance * E * shadow;
    // Sheen (Charlie-like): fibres catch light at grazing view angles
    vec3 L = normalize(u_lightCenter - P);
    vec3 H = normalize(L + V);
    float NoH = clamp(dot(N, H), 0.0, 1.0);
    float sinH = sqrt(max(0.0, 1.0 - NoH * NoH));
    NoV = max(NoV, 0.12); // Or the edge of the near cushion lights up as a white line
    float sheenD = (2.0 + 1.0 / 0.6) * pow(sinH, 1.0 / 0.6) / (2.0 * PI);
    vec3 sheenColor = mix(albedo, vec3(1.0), 0.20) * 0.55; // Mostly its own colour, or the far end turns to mint
    col += sheenColor * sheenD * u_lightRadiance * E * shadow * 0.25 / (4.0 * NoV + 0.5);
    col += albedo * mix(u_ambBottom, u_ambTop, N.y * 0.5 + 0.5) * ao * 1.4;
    return col;
}

float lineMask(float d, float halfW) {
    float w = fwidth(d) * 0.75;
    return 1.0 - smoothstep(halfW - w, halfW + w, abs(d));
}

// Worsted wool: threads one over the other, about a millimetre across. Its height, -1 to 1.
float weaveHeight(vec2 q) {
    vec2 c = floor(q), f = fract(q) - 0.5;
    float over = mod(c.x + c.y, 2.0); // Which thread lies on top here
    float across = over > 0.5 ? f.x : f.y, along = over > 0.5 ? f.y : f.x;
    return (1.0 - 4.0 * across * across) * (1.0 - 2.0 * along * along) * 2.0 - 1.0;
}
// How the threads and the edges of the cushions turn the surface at P.
vec3 clothNormal(vec3 P, vec3 N) {
    if (u_quality == 0) return N;
    // Rubber has no sharp edges: the top rolls over into the face
    float past = max(abs(P.x) - u_table.x, abs(P.z) - u_table.y);
    if (P.y > 0.02) {
        bool side = abs(P.x) - u_table.x > abs(P.z) - u_table.y;
        vec3 in3 = side ? vec3(-sign(P.x), 0.0, 0.0) : vec3(0.0, 0.0, -sign(P.z));
        if (N.y > 0.9) N = normalize(N + in3 * 0.6 * (1.0 - smoothstep(0.0, 0.008, past)) * clamp(1.5 - fwidth(past) * 400.0, 0.0, 1.0));
    }
    vec2 q = (N.y > 0.7 ? P.xz : vec2(P.x + P.z, P.y)) * 900.0;
    float seen = clamp(1.0 - length(fwidth(q)) * 0.9, 0.0, 1.0);
    if (seen <= 0.0) return N;
    float h = weaveHeight(q), hx = weaveHeight(q + vec2(0.2, 0.0)), hz = weaveHeight(q + vec2(0.0, 0.2));
    vec2 slope = vec2(hx - h, hz - h) * 0.45 * seen;
    return normalize(N - (N.y > 0.7 ? vec3(slope.x, 0.0, slope.y) : vec3(slope.x * 0.7, slope.y, slope.x * 0.7)));
}

vec3 clothAlbedo(vec3 P, bool markings) {
    vec3 base = u_clothColor;
    if (u_quality > 0) {
        // Threads close by, felt a little further off, and brushed streaks along the table. Each fades out before it would shimmer.
        vec2 q = P.xz * 900.0;
        float thread = weaveHeight(q) * 0.10 * clamp(1.0 - length(fwidth(q)) * 0.9, 0.0, 1.0);
        vec2 m = P.xz * 330.0;
        float felt = (vnoise(m) - 0.5) * 0.26 * clamp(1.0 - length(fwidth(m)) * 0.8, 0.0, 1.0);
        vec2 l = P.xz * vec2(95.0, 26.0);
        float brushed = (vnoise(l) - 0.5) * 0.10 * clamp(1.0 - length(fwidth(l)) * 0.7, 0.0, 1.0);
        float broad = (vnoise(P.xz * 7.0) - 0.5) * 0.05 + (vnoise(P.xz * 31.0) - 0.5) * 0.04;
        base *= 1.0 + thread + felt + brushed + broad;
    }
    if (!markings) return base;
    if (u_clothEight == 1) {
        const float kRing = 0.046, kBand = 0.007; // Two rings, one above the other from the breaking end
        float d = min(abs(length(P.xz - vec2(0.0, kRing)) - kRing), abs(length(P.xz + vec2(0.0, kRing)) - kRing)) - kBand;
        float w = fwidth(d);
        base = mix(base, vec3(0.42, 0.40, 0.30), 0.18 * (1.0 - smoothstep(-w, w, d)));
    }
    float m = 0.0;
    float hw = u_table.x, hl = u_table.y;
    if (abs(P.x) < hw && abs(P.z) < hl) {
        if (u_markMode == 1) {
            // Snooker: baulk line and D (D opens toward the baulk cushion, +Z)
            m = max(m, lineMask(P.z - u_lineZ, 0.0008));
            float r = length(P.xz - vec2(0.0, u_lineZ));
            if (P.z > u_lineZ) m = max(m, lineMask(r - u_dRadius, 0.0008));
        } else {
            // Pool: head string as a faint chalk line
            m = max(m, 0.45 * lineMask(P.z - u_lineZ, 0.0007));
        }
        for (int i = 0; i < u_spotCount; ++i) {
            float d = length(P.xz - u_spots[i].xy) - u_spots[i].z;
            float w = fwidth(d);
            m = max(m, 1.0 - smoothstep(-w, w, d));
        }
    }
    return mix(base, vec3(0.80, 0.82, 0.80), m * 0.85);
}

void main() {
    g_turn = length(fwidth(normalize(fragNormal)));
    vec4 tex = texture(texture0, fragUV);
    vec3 N = normalize(fragNormal);
    vec3 V = normalize(viewPos - fragPos);
    float facing = dot(N, V);
    if (facing < 0.0 && u_model != 1) // Two-sided lighting for flat hand-built parts. On the rim of a round one the normal
        N = facing > -1.5 * g_turn ? normalize(N - V * facing) : -N; // only leans too far, and turned over it would light up
    vec3 P = fragPos;
    vec3 color = vec3(0.0);
    float alpha = 1.0;
    // What shadeSurface is asked to shade. It and hallGlow are called in one place: a driver copies them out at every call and
    // compiles each copy
    bool surface = true, polished = false;
    vec3 alb = vec3(0.0);
    float rough = 0.5, metal = 0.0, coat = 0.0, coatRough = 0.1, shadow = 1.0, ao = 1.0;

    if (u_model == 3) {
        // Unlit overlay: colours already in display space
        vec4 c = tex * colDiffuse * fragColor;
        finalColor = c;
        return;
    }

    if (u_model == 5) {
        surface = false;
        color = u_emissive * toLinear((tex * fragColor).rgb);
        alpha = tex.a * fragColor.a;
        polished = u_override.x > 0.5;
        if (polished) { N = vec3(0.0, 1.0, 0.0); rough = u_override.y; }
    } else if (u_model == 1 || u_model == 4) {
        bool slate = P.y < 0.002;
        bool clothRegion = true;
        if (u_model == 4) {
            float cw = u_table.z;
            clothRegion = abs(P.x) < u_table.x + cw && abs(P.z) < u_table.y + cw;
        }
        ballOcclusion(P, N, shadow, ao);
        if (clothRegion) {
            surface = false;
            alb = clothAlbedo(P, slate);
            if (u_stored.x > 0.5) alb = mix(vec3(dot(alb, vec3(0.2126, 0.7152, 0.0722))), alb, 0.85) * 0.85; // Wool, not paint
            // Soft occlusion along the cushion base and inside the pocket throats
            if (slate) {
                float dx = u_table.x - abs(P.x), dz = u_table.y - abs(P.z);
                float edge = min(dx, dz);
                float cushAO = mix(0.50, 1.0, pow(clamp(edge / 0.050, 0.0, 1.0), 0.55)); // Deep under the nose, and gone a hand's width out
                cushAO *= mix(0.62, 1.0, smoothstep(-0.004, 0.006, edge));
                for (int i = 0; i < 6; ++i) {
                    float dp = length(P.xz - u_pockets[i].xy) - u_pockets[i].z;
                    cushAO *= mix(0.35, 1.0, smoothstep(0.0, 0.03, dp));
                }
                if (u_quality > 0) cushAO *= mix(0.60, 1.0, smoothstep(0.0, 0.14, edge)); // The rails keep some of the hall's light off
                ao *= cushAO;
                shadow *= mix(0.6, 1.0, cushAO);
            } else if (u_stored.x > 0.5) {
                ao *= fragColor.r;
                shadow *= fragColor.g;
            } else if (u_quality > 0) {
                ao *= mix(0.55, 1.0, smoothstep(0.0, 0.035, P.y)); // Down the face of the cushion
            }
            if (u_quality > 0) shadow *= cueShadow(P) * mix(0.5, 1.0, ao);
            if (!slate && u_model == 4) {
                // Where the cloth is tucked in beside the rail
                float tuck = u_table.z - max(abs(P.x) - u_table.x, abs(P.z) - u_table.y);
                alb *= mix(0.25, 1.0, smoothstep(0.0006, 0.0030, tuck));
            }
            color = shadeCloth(alb, P, clothNormal(P, N), V, shadow, ao);
            if (u_stored.x > 0.5 && !slate) color += alb * u_clothColor * u_lightRadiance * 0.5 * fragColor.b; // The bed lights the cushion
        } else {
            // Wood, satin metal or lacquer: the table says which
            float ox = u_table.x + u_table.w - abs(P.x);
            float oz = u_table.y + u_table.w - abs(P.z);
            float dEdge = min(ox, oz), rd = u_railCaps.w;
            bool flatTop = N.y > 0.98;
            vec2 cr = vec2(rd) - vec2(ox, oz); // Past the start of a round corner on both sides
            bool round_ = rd > 0.0 && cr.x > 0.0 && cr.y > 0.0;
            if (round_) dEdge = rd - length(cr);
            float cut = 0.0;
            vec3 wood = u_railTop.rgb;
            if (u_railTop.w > 0.0 && u_quality > 0) {
                // Veneer: the grain runs along each rail, and they meet at a mitre
                bool side = ox < oz;
                vec2 g = side ? P.zx : P.xz;
                if (rd > 0.0) g.y += P.y; // On down the side
                float wave = vnoise(g * vec2(2.2, 26.0) + (side ? 7.0 : 31.0)) * 5.0;
                float ring = 0.5 + 0.5 * sin(g.y * 330.0 + wave * 2.2);
                float pore = vnoise(g * vec2(46.0, 900.0));
                float fw = clamp(1.0 - length(fwidth(g * vec2(8.0, 330.0))) * 0.25, 0.0, 1.0);
                float grain = mix(0.5, ring * 0.65 + pore * 0.35, fw);
                cut = 0.00055 * ring * fw + 0.00016 * pore * clamp(1.0 - fwidth(g.y) * 1400.0, 0.0, 1.0); // The fine part fades before it would sparkle
                wood = mix(u_railTop.rgb * 0.7, u_railTop.rgb * 1.7, grain * grain * 0.42);
                wood *= 1.0 - 0.7 * lineMask(ox - oz, 0.0006) * step(0.98, N.y) * step(max(ox, oz), u_table.w);
            }
            // The outer edge is rounded over
            vec3 out3 = ox < oz ? vec3(sign(P.x), 0.0, 0.0) : vec3(0.0, 0.0, sign(P.z));
            if (rd <= 0.0) N = normalize(N + out3 * 0.9 * (1.0 - smoothstep(0.0, 0.006, dEdge)));
            alb = wood;
            rough = 0.54;
            // Chrome castings: an L over each corner of the rail, a plate across each waist
            float cap = 0.0;
            float reach = u_railCaps.x, waist = u_railCaps.y;
            if (rd > 0.0) { reach += (0.055 - min(ox, oz)) * 0.55; waist += (0.055 - ox) * 0.45; } // Cut on the slant
            if (u_railCaps.x > 0.0) cap = 1.0 - smoothstep(reach - 0.0015, reach, max(ox, oz));
            if (u_railCaps.y > 0.0) cap = max(cap, 1.0 - smoothstep(waist - 0.0015, waist, abs(P.z)));
            float lip = rd > 0.0 && u_railCaps.x > 0.0 ? 1.0 - smoothstep(0.0165, 0.0175, dEdge) : 0.0; // Metal along the edge all round
            cap = max(cap, lip);
            if (rd > 0.0 && cap > 0.0 && flatTop) { // Slightly domed towards the outside
                vec2 o2 = round_ ? sign(P.xz) * cr / max(length(cr), 1e-4) : out3.xz;
                N = normalize(N + vec3(o2.x, 0.0, o2.y) * 0.30 * (1.0 - smoothstep(0.010, 0.080, dEdge)));
            }
            if (cap > 0.0) {
                // A dark seam where the casting meets the rail
                float seam = 1.0 - 0.75 * lineMask(min(abs(max(ox, oz) - reach), abs(abs(P.z) - waist)), 0.0012);
                vec3 plate = vec3(0.62, 0.63, 0.65);
                float dull = u_railCaps.z; // Brushed, not polished: fine scratches along the rail
                if (dull > 0.0) plate = mix(plate, vec3(0.20, 0.205, 0.22), dull) * (0.93 + 0.14 * vnoise((ox < oz ? P.zx : P.xz) * vec2(12.0, 1400.0)) * clamp(1.0 - length(fwidth(P.xz)) * 900.0, 0.0, 1.0));
                if (rd > 0.0) { // Satin: long soft scratches
                    vec2 b2 = ox < oz ? P.zx : P.xz;
                    plate *= 0.50 * (0.80 + 0.40 * vnoise(b2 * vec2(5.0, 420.0)) * clamp(1.0 - length(fwidth(P.xz)) * 260.0, 0.0, 1.0));
                }
                alb = mix(alb, plate * seam, cap);
                rough = mix(rough, dull > 0.0 ? 0.40 : 0.24, cap);
                metal = mix(metal, 0.9, cap);
            }
            if (cut > 0.0 && cap < 0.5) N = relief(P, N, cut); // The grain can be felt
            if (u_quality > 0) {
                for (int i = 0; i < 6; ++i) ao *= mix(0.35, 1.0, smoothstep(0.0, 0.06, length(P.xz - u_pockets[i].xy) - u_pockets[i].z));
                shadow *= cueShadow(P);
            }
            // Rubbed down, not polished
            coat = (1.0 - cap) * (rd <= 0.0 ? 0.62 : flatTop ? (u_railTop.w > 0.0 ? 0.36 : 0.62) : 0.22);
        }
    } else {
        bool stored = u_stored.x > 0.5;
        alb = toLinear((tex * colDiffuse * (stored ? vec4(1.0) : fragColor)).rgb);
        rough = fragPBR.x;
        metal = fragPBR.y;
        if (u_override.x > 0.5) { rough = u_override.y; metal = u_override.z; }
        coat = u_clearcoat.x;
        coatRough = u_clearcoat.y;
        if (u_model == 7) {
            // Lacquer, then thread, then metal
            float m = clamp(tex.a * 2.0 - 1.0, 0.0, 1.0), l = clamp(1.0 - tex.a * 2.0, 0.0, 1.0);
            rough = mix(mix(0.88, 0.22, l), 0.24, m);
            metal = m;
            coat *= max(l, m);
        }
        if (u_model == 6) {
            // Woven net lattice
            vec2 g = vec2(fragUV.x * 28.0 + fragUV.y * 9.0, fragUV.x * 28.0 - fragUV.y * 9.0);
            vec2 f = abs(fract(g) - 0.5);
            alpha = min(f.x, f.y) > 0.13 ? 0.0 : 1.0; // Without `discard` anywhere, the card may skip what is hidden
            alb *= mix(0.10, 0.45, smoothstep(-0.20, -0.03, P.y)); // The deeper, the darker
        }
        if (stored) {
            ao = fragColor.r;
            shadow = fragColor.g;
            g_cloth = fragColor.b;
            g_glare = 0.26; // Players aim along these rails
            if (N.y > 0.3 && P.y > -0.02) shadow *= cueShadow(P);
            if (coat > 0.9 && u_stored.y > 0.0) alb *= mix(0.45, 1.45, tex.a); // The grain of the wood, deep under its polish
            else if (metal > 0.5 && u_stored.y > 0.0) alb *= mix(0.62, 1.30, tex.a); // Brushed
            if (u_stored.y > 0.0) N = relief(P, N, (tex.a - 0.5) * u_stored.y);
        } else if (P.y < -0.25) {
            // Below the cabinet: the table body blocks the canopy (soft, widening with depth)
            vec2 hO = u_table.xy + vec2(u_table.w);
            vec2 q = abs(P.xz) - hO;
            float sd = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
            float pen = 0.10 + 0.35 * (0.05 - P.y);
            float s = smoothstep(-pen, pen, sd);
            shadow *= s;
            ao *= mix(0.45, 1.0, s);
        }
        if (u_room.x > 0.0) { // Where walls, floor and ceiling meet, little light gets in
            vec3 off = max(vec3(u_room.x - abs(P.x), min(P.y - u_room.z, u_room.z + u_room.w - P.y), u_room.y - abs(P.z)), 0.0);
            vec3 open = 1.0 - (0.42 * exp(-off * 5.0) + 0.22 * exp(-off * 1.1)) * (1.0 - abs(N));
            ao *= open.x * open.y * open.z;
        }
        if (u_model == 2) {
            // Balls: shadowing from other balls only, plus floor-of-ball darkening
            ao = mix(0.35, 1.0, smoothstep(-0.9, 0.2, N.y));
            if (u_quality > 0) { // Dark where another ball is close, and down by the cloth
                float r = max(u_balls[0].w, 0.01), near = 1.0;
                for (int i = 0; i < u_ballCount; ++i) {
                    vec3 o = P - u_balls[i].xyz;
                    float d2 = dot(o, o);
                    if (d2 > 1.1 * r * r && d2 < 25.0 * r * r) near *= 1.0 - 0.95 * sphOcclusion(P, N, u_balls[i]);
                }
                ao *= near * mix(0.35, 1.0, smoothstep(0.0, 1.1 * r, P.y));
                shadow *= mix(0.45, 1.0, near);
            }
        }
        alpha *= colDiffuse.a;
    }
    if ((surface || polished) && u_glowCount > 0) {
        float r = clamp(rough, 0.03, 1.0);
        g_glow = hallGlow(P, N, V, alb * (1.0 - metal), headOn(alb, metal, coat), r * r);
        if (polished) color += g_glow;
    }
    if (surface) {
        color = shadeSurface(alb, rough, metal, coat, coatRough, P, N, V, shadow, ao);
        if (u_model == 2 && u_quality > 0) {
            // Light goes a little way into the resin and comes out beside where it went in: past the edge of the shadow, at
            // the rim, and up from the lit cloth
            float lit = dot(N, normalize(u_lightCenter - P));
            float round_ = clamp((lit + 0.75) / 1.75, 0.0, 1.0);
            float rim = clamp(1.0 - abs(dot(N, V)), 0.0, 1.0);
            vec3 deep = pow(max(alb, vec3(0.004)), vec3(0.70, 0.86, 0.95));
            color += (deep * (0.30 * max(round_ * round_ - 0.65 * max(lit, 0.0), 0.0) + 0.045 * rim * rim * sqrt(rim)) + u_clothColor * alb * 0.5 * max(-N.y, 0.0)) * u_lightRadiance * ao;
        }
    }

    if (u_around < 1.0) color *= mix(1.0, u_around, smoothstep(0.1, 1.4, length(max(abs(P.xz) - (u_table.xy + vec2(u_table.w)), vec2(0.0)))));
    finalColor = vec4(toDisplay(color), alpha);
}
)GLSL";

void setVec3(Shader& s, int loc, Vector3 v) { SetShaderValue(s, loc, &v, SHADER_UNIFORM_VEC3); }

} // namespace

bool PbrShader::init() {
    const auto compile = [](Shader& shader, const char* rest) {
        shader = LoadShaderFromMemory(kVertexShader, (std::string("#version 330\n") + kGradeGlsl + kDisplay + rest).c_str());
        if (shader.id != 0 && shader.id != rlGetShaderIdDefault()) return true;
        shader = Shader{};
        return false;
    };
    if (!compile(shader_, kFragmentShader)) return false;
    if (!compile(sheer_, kSheerShader)) return shutdown(), false;
    sheer_.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(sheer_, "matModel");
    sheer_.locs[SHADER_LOC_MATRIX_NORMAL] = GetShaderLocation(sheer_, "matNormal");
    locSheerEmissive_ = GetShaderLocation(sheer_, "u_emissive");
    locSheerExposure_ = GetShaderLocation(sheer_, "u_exposure");
    locSheerTonemap_ = GetShaderLocation(sheer_, "u_tonemap");
    locSheerResolution_ = GetShaderLocation(sheer_, "u_resolution");
    locSheerTime_ = GetShaderLocation(sheer_, "u_time");
    Shader& s = shader_;
    s.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(s, "matModel");
    s.locs[SHADER_LOC_MATRIX_NORMAL] = GetShaderLocation(s, "matNormal");
    s.locs[SHADER_LOC_VECTOR_VIEW] = GetShaderLocation(s, "viewPos");
    locViewPos_ = s.locs[SHADER_LOC_VECTOR_VIEW];
    locModel_ = GetShaderLocation(s, "u_model");
    locOverride_ = GetShaderLocation(s, "u_override");
    locClearcoat_ = GetShaderLocation(s, "u_clearcoat");
    locStored_ = GetShaderLocation(s, "u_stored");
    locEmissive_ = GetShaderLocation(s, "u_emissive");
    locRoom_ = GetShaderLocation(s, "u_room");
    locLightCenter_ = GetShaderLocation(s, "u_lightCenter");
    locLightHalf_ = GetShaderLocation(s, "u_lightHalf");
    locLightRad_ = GetShaderLocation(s, "u_lightRadiance");
    locAmbTop_ = GetShaderLocation(s, "u_ambTop");
    locAmbBot_ = GetShaderLocation(s, "u_ambBottom");
    locFillDir_ = GetShaderLocation(s, "u_fillDir");
    locFillColor_ = GetShaderLocation(s, "u_fillColor");
    locExposure_ = GetShaderLocation(s, "u_exposure");
    locTonemap_ = GetShaderLocation(s, "u_tonemap");
    locResolution_ = GetShaderLocation(s, "u_resolution");
    locQuality_ = GetShaderLocation(s, "u_quality");
    locTime_ = GetShaderLocation(s, "u_time");
    locBalls_ = GetShaderLocation(s, "u_balls");
    locBallCount_ = GetShaderLocation(s, "u_ballCount");
    locBallColor_ = GetShaderLocation(s, "u_ballColor");
    locCueTip_ = GetShaderLocation(s, "u_cueTip");
    locCueButt_ = GetShaderLocation(s, "u_cueButt");
    locLamp_ = GetShaderLocation(s, "u_lamp");
    locAround_ = GetShaderLocation(s, "u_around");
    locMirrors_ = GetShaderLocation(s, "u_mirrors");
    locGlows_ = GetShaderLocation(s, "u_glows");
    locGlowColor_ = GetShaderLocation(s, "u_glowColor");
    locGlowCount_ = GetShaderLocation(s, "u_glowCount");
    locTable_ = GetShaderLocation(s, "u_table");
    locClothColor_ = GetShaderLocation(s, "u_clothColor");
    locClothEight_ = GetShaderLocation(s, "u_clothEight");
    locMarkMode_ = GetShaderLocation(s, "u_markMode");
    locLineZ_ = GetShaderLocation(s, "u_lineZ");
    locDRadius_ = GetShaderLocation(s, "u_dRadius");
    locSpots_ = GetShaderLocation(s, "u_spots");
    locSpotCount_ = GetShaderLocation(s, "u_spotCount");
    locPockets_ = GetShaderLocation(s, "u_pockets");
    locRailTop_ = GetShaderLocation(s, "u_railTop");
    locRailCaps_ = GetShaderLocation(s, "u_railCaps");
    setModel(ShadingModel::Standard);
    setSurfaceOverride(false);
    setClearcoat(0.0f);
    white_ = proctex::upload(GenImageColor(2, 2, WHITE));
    return true;
}

Material PbrShader::material() const {
    Material m = LoadMaterialDefault();
    m.shader = shader_;
    m.maps[MATERIAL_MAP_DIFFUSE].texture = white_;
    return m;
}

Material PbrShader::sheerMaterial() const {
    Material m = material();
    m.shader = sheer_;
    return m;
}

void PbrShader::shutdown() {
    if (shader_.id != 0) UnloadShader(shader_);
    if (sheer_.id != 0) UnloadShader(sheer_);
    sheer_ = Shader{};
    if (white_.id != 0) UnloadTexture(white_);
    shader_ = Shader{};
    white_ = Texture2D{};
}

void PbrShader::beginFrame(const Camera3D& cam, const SceneLighting& light, const ClothParams& cloth,
                           int quality, bool tonemap, Vector2 resolution, float timeSeconds) {
    if (!ready()) return;
    Shader& s = shader_;
    setVec3(s, locViewPos_, cam.position);
    setVec3(s, locLightCenter_, light.canopyCenter);
    SetShaderValue(s, locLightHalf_, &light.canopyHalf, SHADER_UNIFORM_VEC2);
    setVec3(s, locLightRad_, light.canopyRadiance);
    setVec3(s, locAmbTop_, light.ambientTop);
    setVec3(s, locAmbBot_, light.ambientBottom);
    setVec3(s, locFillDir_, light.fillDir);
    setVec3(s, locFillColor_, light.fillColor);
    SetShaderValue(s, locExposure_, &light.exposure, SHADER_UNIFORM_FLOAT);
    SetShaderValue(s, locLamp_, &light.lamp, SHADER_UNIFORM_INT);
    const int mirrors = light.mirrors ? 1 : 0;
    SetShaderValue(s, locMirrors_, &mirrors, SHADER_UNIFORM_INT);
    SetShaderValue(s, locAround_, &light.around, SHADER_UNIFORM_FLOAT);
    SetShaderValueV(s, locGlows_, light.glows.data(), SHADER_UNIFORM_VEC4, 8);
    SetShaderValueV(s, locGlowColor_, light.glowColors.data(), SHADER_UNIFORM_VEC3, 8);
    const int glowCount = std::clamp(quality == 0 ? std::min(light.glowCount, 4) : light.glowCount, 0, 8);
    SetShaderValue(s, locGlowCount_, &glowCount, SHADER_UNIFORM_INT);
    const int tm = !tonemap ? 0 : quality > 0 ? 2 : 1;
    SetShaderValue(s, locTonemap_, &tm, SHADER_UNIFORM_INT);
    SetShaderValue(s, locResolution_, &resolution, SHADER_UNIFORM_VEC2);
    SetShaderValue(s, locQuality_, &quality, SHADER_UNIFORM_INT);
    SetShaderValue(s, locTime_, &timeSeconds, SHADER_UNIFORM_FLOAT);
    SetShaderValue(sheer_, locSheerExposure_, &light.exposure, SHADER_UNIFORM_FLOAT);
    SetShaderValue(sheer_, locSheerTonemap_, &tm, SHADER_UNIFORM_INT);
    SetShaderValue(sheer_, locSheerResolution_, &resolution, SHADER_UNIFORM_VEC2);
    SetShaderValue(sheer_, locSheerTime_, &timeSeconds, SHADER_UNIFORM_FLOAT);

    const Vector4 table{cloth.halfWidth, cloth.halfLength, cloth.cushionDepth, cloth.railOuter};
    SetShaderValue(s, locTable_, &table, SHADER_UNIFORM_VEC4);
    setVec3(s, locClothColor_, cloth.clothColor);
    const int eight = cloth.eight ? 1 : 0;
    SetShaderValue(s, locClothEight_, &eight, SHADER_UNIFORM_INT);
    SetShaderValue(s, locMarkMode_, &cloth.markMode, SHADER_UNIFORM_INT);
    SetShaderValue(s, locLineZ_, &cloth.lineZ, SHADER_UNIFORM_FLOAT);
    SetShaderValue(s, locDRadius_, &cloth.dRadius, SHADER_UNIFORM_FLOAT);
    SetShaderValueV(s, locSpots_, cloth.spots.data(), SHADER_UNIFORM_VEC3, 8);
    const int spotCount = std::clamp(cloth.spotCount, 0, 8);
    SetShaderValue(s, locSpotCount_, &spotCount, SHADER_UNIFORM_INT);
    SetShaderValueV(s, locPockets_, cloth.pockets.data(), SHADER_UNIFORM_VEC3, 6);
    SetShaderValue(s, locRailTop_, &cloth.railTop, SHADER_UNIFORM_VEC4);
    SetShaderValue(s, locRailCaps_, &cloth.railCaps, SHADER_UNIFORM_VEC4);
}

void PbrShader::setBallOccluders(const Vector4* balls, int count) {
    if (!ready()) return;
    count = std::clamp(count, 0, 24);
    if (count > 0) SetShaderValueV(shader_, locBalls_, balls, SHADER_UNIFORM_VEC4, count);
    SetShaderValue(shader_, locBallCount_, &count, SHADER_UNIFORM_INT);
}

void PbrShader::setBallColors(const Vector3* colors, int count) {
    if (ready() && count > 0) SetShaderValueV(shader_, locBallColor_, colors, SHADER_UNIFORM_VEC3, std::min(count, 24));
}

void PbrShader::setCueShade(const CueShade& c) {
    if (!ready()) return;
    const auto v = [](const Vec3& a, double r) { return Vector4{static_cast<float>(a.x), static_cast<float>(a.y), static_cast<float>(a.z), static_cast<float>(r)}; };
    const Vector4 tip = v(c.tip, c.tipRadius), butt = v(c.butt, c.buttRadius);
    SetShaderValue(shader_, locCueTip_, &tip, SHADER_UNIFORM_VEC4);
    SetShaderValue(shader_, locCueButt_, &butt, SHADER_UNIFORM_VEC4);
}

void PbrShader::setModel(ShadingModel m) {
    if (!ready()) return;
    const int v = static_cast<int>(m);
    SetShaderValue(shader_, locModel_, &v, SHADER_UNIFORM_INT);
}

void PbrShader::setSurfaceOverride(bool enabled, float roughness, float metallic) {
    if (!ready()) return;
    const Vector3 v{enabled ? 1.0f : 0.0f, roughness, metallic};
    SetShaderValue(shader_, locOverride_, &v, SHADER_UNIFORM_VEC3);
}

void PbrShader::setClearcoat(float amount, float roughness) {
    if (!ready()) return;
    const Vector2 v{amount, roughness};
    SetShaderValue(shader_, locClearcoat_, &v, SHADER_UNIFORM_VEC2);
}

void PbrShader::setStoredLight(bool on, float relief) {
    if (!ready()) return;
    const Vector2 v{on ? 1.0f : 0.0f, relief};
    SetShaderValue(shader_, locStored_, &v, SHADER_UNIFORM_VEC2);
}

void PbrShader::setRoom(Vector4 room) {
    if (!ready()) return;
    SetShaderValue(shader_, locRoom_, &room, SHADER_UNIFORM_VEC4);
}

void PbrShader::setSheer(Vector3 radiance) {
    if (ready()) setVec3(sheer_, locSheerEmissive_, radiance);
}

void PbrShader::setEmissive(Vector3 radiance) {
    if (!ready()) return;
    setVec3(shader_, locEmissive_, radiance);
}

} // namespace snooker::renderer
