#include "app/renderer/trail_renderer.hpp"

#include <raylib.h>
#include <rlgl.h>

#include <algorithm>
#include <cmath>

namespace snooker::renderer {
namespace {

Color trailColor(const BallState& b) {
    if (b.id == kCueBallId) return {250, 250, 245, 255};
    Color c{230, 230, 230, 255};
    const bool snooker = b.group >= BallGroup::SnookerRed;
    if (!snooker) {
        switch ((b.number - 1) % 8 + 1) {
            case 1: c = {247, 199, 32, 255}; break;
            case 2: c = {60, 110, 230, 255}; break;
            case 3: c = {230, 60, 50, 255}; break;
            case 4: c = {150, 80, 200, 255}; break;
            case 5: c = {245, 130, 40, 255}; break;
            case 6: c = {60, 190, 110, 255}; break;
            case 7: c = {170, 60, 60, 255}; break;
            default: c = {40, 40, 40, 255}; break; // 8-ball
        }
    } else {
        switch (b.color) {
            case BallColor::Red: c = {220, 40, 40, 255}; break;
            case BallColor::Yellow: c = {246, 206, 30, 255}; break;
            case BallColor::Green: c = {40, 170, 80, 255}; break;
            case BallColor::Brown: c = {150, 90, 40, 255}; break;
            case BallColor::Blue: c = {50, 100, 230, 255}; break;
            case BallColor::Pink: c = {245, 150, 180, 255}; break;
            case BallColor::Black: c = {40, 40, 40, 255}; break;
            case BallColor::Cue: break;
        }
    }
    // Lift toward white so every colour reads on green cloth (the black ball turns grey)
    auto lift = [](unsigned char v) { return static_cast<unsigned char>(v + (255 - v) * 0.45f); };
    return {lift(c.r), lift(c.g), lift(c.b), 255};
}

} // namespace

void drawBallTrails(const app::BallTrails& trails, const TableState& table, double ballRadius) {
    const double alpha = trails.opacity();
    if (alpha <= 0.0) return;
    const float y = 0.0011f;
    const float halfW = static_cast<float>(ballRadius) * 0.11f; // ~3 mm wide ribbon
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    rlSetTexture(0);
    rlBegin(RL_TRIANGLES);
    for (const BallState& b : table.balls) {
        if (b.id < 0 || b.id >= kMaxBalls || !b.inTable) continue;
        const app::BallTrails::Trail& t = trails.trail(b.id);
        if (t.count < 2) continue;
        const Color col = trailColor(b);
        for (int i = 0; i + 1 < t.count; ++i) {
            const Vec2 p0 = t.at(i), p1 = t.at(i + 1);
            Vec2 d = p1 - p0;
            const double len = d.length();
            if (len < 1e-6) continue;
            d = d * (1.0 / len);
            const float nx = static_cast<float>(-d.z) * halfW, nz = static_cast<float>(d.x) * halfW;
            // Older points fade: the newest end is strongest
            const float a0 = static_cast<float>(alpha * (0.25 + 0.6 * i / (t.count - 1)));
            const float a1 = static_cast<float>(alpha * (0.25 + 0.6 * (i + 1) / (t.count - 1)));
            const auto A0 = static_cast<unsigned char>(std::clamp(a0, 0.0f, 1.0f) * 255.0f);
            const auto A1 = static_cast<unsigned char>(std::clamp(a1, 0.0f, 1.0f) * 255.0f);
            const float x0 = static_cast<float>(p0.x), z0 = static_cast<float>(p0.z);
            const float x1 = static_cast<float>(p1.x), z1 = static_cast<float>(p1.z);
            rlColor4ub(col.r, col.g, col.b, A0);
            rlVertex3f(x0 - nx, y, z0 - nz);
            rlVertex3f(x0 + nx, y, z0 + nz);
            rlColor4ub(col.r, col.g, col.b, A1);
            rlVertex3f(x1 + nx, y, z1 + nz);
            rlColor4ub(col.r, col.g, col.b, A0);
            rlVertex3f(x0 - nx, y, z0 - nz);
            rlColor4ub(col.r, col.g, col.b, A1);
            rlVertex3f(x1 + nx, y, z1 + nz);
            rlVertex3f(x1 - nx, y, z1 - nz);
        }
    }
    rlEnd();
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
}

} // namespace snooker::renderer
