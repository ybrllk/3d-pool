#pragma once

#include "app/app_settings.hpp"
#include "core/types.hpp"

#include <raylib.h>

namespace snooker::renderer {

// Potato-PC-friendly glossy phenolic snooker ball renderer:
// Uses a lightweight OpenGL 3.3 analytical pendant-canopy specular shader + soft dark contact shadow decals.
class BallRenderer {
public:
    void init(double ballRadius);
    void shutdown();
    void draw(const TableState& state, const Camera3D& camera,
              int highlightBallId, const app::AppSettings& settings) const;

    static Color colorForBall(BallColor c);

private:
    Model sphereLow_{};
    Model sphereHigh_{};
    Shader ballShader_{};
    Texture2D shadowDecal_{};
    int locViewPos_ = -1;
    int locBallColor_ = -1;
    int locHighlight_ = -1;
    double radius_ = 0.02625;
    bool initialized_ = false;

    void createShadowTexture();
};

} // namespace snooker::renderer
