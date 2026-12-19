#pragma once

#include <raylib.h>

#include <array>

namespace snooker::renderer {

// Ultra preset: the scene renders linear HDR into an RGBA16F target; bloom (soft threshold,
// 5-level down/up chain), ACES tonemap, vignette and FXAA are applied on the way to the screen.
class PostProcess {
public:
    bool init(int width, int height);
    void shutdown();
    bool ready() const { return ready_; }
    // Rebuilds targets if the framebuffer size changed (window resize / fullscreen toggle).
    void resize(int width, int height);

    void beginScene();   // Binds the HDR target (call before BeginMode3D)
    void endScene();     // Unbinds it
    // Runs bloom + tonemap + FXAA and draws the result to the current framebuffer.
    void present(float bloomStrength = 0.06f, float threshold = 1.1f);

    int width() const { return width_; }
    int height() const { return height_; }

private:
    static constexpr int kLevels = 5;
    RenderTexture2D hdr_{};
    RenderTexture2D ldr_{};
    std::array<RenderTexture2D, kLevels> bloom_{};
    Shader prefilter_{}, down_{}, up_{}, composite_{}, fxaa_{};
    int width_ = 0, height_ = 0;
    bool ready_ = false;

    void createTargets();
    void destroyTargets();
};

} // namespace snooker::renderer
