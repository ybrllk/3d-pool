#pragma once
// GPU timing of the 3D scene (GL_TIME_ELAPSED queries) and the driver's GPU name, for the
// F3 performance readout. Results arrive a couple of frames late so the CPU never stalls.

#include <array>
#include <string>

namespace snooker::renderer {

class GpuTimer {
public:
    void init();
    void shutdown();
    void begin();
    void end();
    // Latest finished measurement in ms, or -1 when none is ready.
    double lastMs() const { return lastMs_; }
    const std::string& rendererName() const { return renderer_; }
    const std::string& vendorName() const { return vendor_; }

private:
    static constexpr int kQueries = 4;
    std::array<unsigned int, kQueries> ids_{};
    std::array<bool, kQueries> pending_{};
    int cursor_ = 0;
    bool active_ = false;
    bool ready_ = false;
    double lastMs_ = -1.0;
    std::string renderer_, vendor_;
};

} // namespace snooker::renderer
