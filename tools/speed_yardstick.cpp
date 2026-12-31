// How fast is this machine? Draws a scene that never changes and prints how long one picture takes ("yardstick_ms=12.3").
// scripts/run_e2e.py judges the speed of the game by it: GitHub lends a different machine for every run, and the slowest
// take almost twice as long as the fastest. Do not change the scene: the limit in run_e2e.py is measured with it.
//
// Like the game without a graphics card, about half of the time goes into many small triangles and half into the colour of
// each pixel.

#include <raylib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

const char* kVertex = R"(#version 330
in vec3 vertexPosition;
in vec3 vertexNormal;
uniform mat4 mvp;
out vec3 at;
out vec3 facing;
void main() { at = vertexPosition; facing = vertexNormal; gl_Position = mvp * vec4(vertexPosition, 1.0); }
)";

const char* kFragment = R"(#version 330
in vec3 at;
in vec3 facing;
uniform int rounds;
out vec4 color;
void main() {
    vec3 n = normalize(facing), sum = vec3(0.02);
    for (int i = 0; i < rounds; ++i) {
        float k = float(i);
        vec3 d = vec3(sin(k * 1.7) * 3.0, 2.0 + cos(k), cos(k * 2.3) * 3.0) - at;
        float far2 = dot(d, d);
        vec3 l = d * inversesqrt(far2);
        sum += vec3(0.5, 0.4, 0.3) * max(dot(n, l), 0.0) / (1.0 + far2) + pow(max(dot(n, normalize(l + vec3(0.0, 1.0, 0.0))), 0.0), 24.0) * 0.05;
    }
    color = vec4(pow(sum / (1.0 + sum), vec3(1.0 / 2.2)), 1.0);
}
)";

// A tube with small bumps, `around` by `along` faces of two triangles each
Mesh tube(float x, float radius, int around, int along) {
    Mesh m{};
    m.vertexCount = (around + 1) * (along + 1);
    m.triangleCount = around * along * 2;
    m.vertices = static_cast<float*>(MemAlloc(static_cast<unsigned>(m.vertexCount) * 3 * sizeof(float)));
    m.normals = static_cast<float*>(MemAlloc(static_cast<unsigned>(m.vertexCount) * 3 * sizeof(float)));
    m.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned>(m.triangleCount) * 3 * sizeof(unsigned short)));
    int v = 0, i = 0;
    for (int b = 0; b <= along; ++b)
        for (int a = 0; a <= around; ++a, ++v) {
            const float turn = 6.2831853f * static_cast<float>(a) / static_cast<float>(around), r = radius * (1.0f + 0.04f * std::sin(static_cast<float>(b) * 0.9f));
            m.normals[v * 3] = std::cos(turn);
            m.normals[v * 3 + 1] = std::sin(turn);
            m.normals[v * 3 + 2] = 0.0f;
            m.vertices[v * 3] = x + r * std::cos(turn);
            m.vertices[v * 3 + 1] = r * std::sin(turn);
            m.vertices[v * 3 + 2] = -2.0f + 4.0f * static_cast<float>(b) / static_cast<float>(along);
        }
    for (int b = 0; b < along; ++b)
        for (int a = 0; a < around; ++a) {
            const int p = b * (around + 1) + a, q = p + around + 1;
            for (const int k : {p, p + 1, q, p + 1, q + 1, q}) m.indices[i++] = static_cast<unsigned short>(k);
        }
    UploadMesh(&m, false);
    return m;
}

} // namespace

int main(int argc, char** argv) {
    const int width = argc > 2 ? std::atoi(argv[1]) : 1440, height = argc > 2 ? std::atoi(argv[2]) : 900;
    if (width < 64 || height < 64) return 2;
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(width, height, "yardstick");
    if (!IsWindowReady()) return 2;
    Material look = LoadMaterialDefault();
    look.shader = LoadShaderFromMemory(kVertex, kFragment);
    const int rounds = GetShaderLocation(look.shader, "rounds");
    std::vector<Mesh> tubes;
    for (int k = 0; k < 9; ++k) tubes.push_back(tube((static_cast<float>(k) - 4.0f) * 0.42f, 0.18f, 100, 140));
    const Mesh floor = GenMeshPlane(12.0f, 12.0f, 1, 1);
    const Matrix still{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const Camera3D camera{{0.0f, 2.2f, 3.4f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 45.0f, CAMERA_PERSPECTIVE};

    constexpr int kWarmUp = 10, kPictures = 60;
    std::vector<double> ms;
    double last = GetTime();
    for (int f = 0; f < kWarmUp + kPictures; ++f) {
        BeginDrawing();
        ClearBackground(BLACK);
        BeginMode3D(camera);
        const int few = 8, many = 20;
        SetShaderValue(look.shader, rounds, &few, SHADER_UNIFORM_INT);
        for (const Mesh& t : tubes) DrawMesh(t, look, still);
        SetShaderValue(look.shader, rounds, &many, SHADER_UNIFORM_INT);
        DrawMesh(floor, look, still);
        EndMode3D();
        EndDrawing();
        const double now = GetTime();
        if (f >= kWarmUp) ms.push_back((now - last) * 1000.0);
        last = now;
    }
    std::nth_element(ms.begin(), ms.begin() + kPictures / 2, ms.end());
    std::printf("yardstick_ms=%.2f\n", ms[kPictures / 2]);
    if (argc > 3) TakeScreenshot(argv[3]);
    CloseWindow();
    return 0;
}
