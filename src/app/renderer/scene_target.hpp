#pragma once

#include "app/app_settings.hpp"

namespace snooker::renderer {

// Off-screen buffer for the 3D scene, so its resolution and edge smoothing follow the quality
// setting at once and the menus stay at full sharpness. If the driver refuses it, the scene
// simply draws straight to the window.
class SceneTarget {
public:
    bool init(int windowW, int windowH, const app::QualityPreset& preset);
    void shutdown();
    void resize(int windowW, int windowH);

    void begin();   // Call before ClearBackground / BeginMode3D
    void present(); // Copies the scene to the window and draws there again

    bool ready() const { return fbo_ != 0; }
    int width() const { return size_.width; }
    int height() const { return size_.height; }
    int samples() const { return samples_; }

private:
    bool create();

    app::QualityPreset preset_{};
    app::SceneSize size_{};
    int windowW_ = 0, windowH_ = 0;
    int samples_ = 0;
    bool wanted_ = false; // Between init and shutdown, even if the driver refused
    unsigned int fbo_ = 0, color_ = 0, depth_ = 0;
};

unsigned int takeGlError(); // The first error since the last call, 0 for none; for the E2E suite

} // namespace snooker::renderer
