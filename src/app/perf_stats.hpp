#pragma once
// Frame-time bookkeeping for the F3 performance readout (Raylib-free, unit-tested).

#include <array>
#include <cstddef>

namespace snooker::app {

// One frame's timings in milliseconds. gpuSceneMs < 0 means the GPU timer had no result.
struct FrameSample {
    double frameMs = 0.0;     // Wall time from one frame start to the next
    double logicMs = 0.0;     // Input, match update, camera
    double sceneCpuMs = 0.0;  // CPU time submitting the 3D scene
    double uiMs = 0.0;        // ImGui build and draw
    double presentMs = 0.0;   // Buffer swap (includes VSync wait and GPU back-pressure)
    double gpuSceneMs = -1.0; // GPU time of the 3D scene (timer query)
};

enum class Bottleneck { None, Gpu, Cpu, VSync };

struct PerfSummary {
    FrameSample avg{};
    double worstFrameMs = 0.0;
    double fps = 0.0;
    bool hasGpu = false;
    std::size_t samples = 0;
};

class PerfStats {
public:
    static constexpr std::size_t kWindow = 120;

    void add(const FrameSample& s);
    void clear();
    PerfSummary summary() const;

private:
    std::array<FrameSample, kWindow> ring_{};
    std::size_t next_ = 0;
    std::size_t count_ = 0;
};

// What limits the frame rate: GPU when the scene alone takes most of the frame, VSync (or
// the FPS cap) when the frame waits in present without the GPU being busy, else CPU.
Bottleneck classify(const PerfSummary& s, bool frameLimited);
const char* bottleneckLabel(Bottleneck b);

// Swap interval for VSync: -1 (adaptive: a late frame tears instead of halving the rate)
// when the driver supports swap-control-tear, else 1.
int vsyncSwapInterval(bool tearSupported);

} // namespace snooker::app
