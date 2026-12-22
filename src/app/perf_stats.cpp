#include "app/perf_stats.hpp"

#include "app/text/strings.hpp"

#include <algorithm>

namespace snooker::app {

void PerfStats::add(const FrameSample& s) {
    ring_[next_] = s;
    next_ = (next_ + 1) % kWindow;
    count_ = std::min(count_ + 1, kWindow);
}

void PerfStats::clear() {
    next_ = 0;
    count_ = 0;
}

PerfSummary PerfStats::summary() const {
    PerfSummary out{};
    out.samples = count_;
    if (count_ == 0) return out;
    std::size_t gpuN = 0;
    double gpuSum = 0.0;
    for (std::size_t i = 0; i < count_; ++i) {
        const FrameSample& s = ring_[i];
        out.avg.frameMs += s.frameMs;
        out.avg.logicMs += s.logicMs;
        out.avg.sceneCpuMs += s.sceneCpuMs;
        out.avg.uiMs += s.uiMs;
        out.avg.presentMs += s.presentMs;
        out.worstFrameMs = std::max(out.worstFrameMs, s.frameMs);
        if (s.gpuSceneMs >= 0.0) {
            gpuSum += s.gpuSceneMs;
            ++gpuN;
        }
    }
    const double n = static_cast<double>(count_);
    out.avg.frameMs /= n;
    out.avg.logicMs /= n;
    out.avg.sceneCpuMs /= n;
    out.avg.uiMs /= n;
    out.avg.presentMs /= n;
    out.hasGpu = gpuN > 0;
    out.avg.gpuSceneMs = out.hasGpu ? gpuSum / static_cast<double>(gpuN) : -1.0;
    out.fps = out.avg.frameMs > 1e-6 ? 1000.0 / out.avg.frameMs : 0.0;
    return out;
}

Bottleneck classify(const PerfSummary& s, bool frameLimited) {
    if (s.samples == 0 || s.avg.frameMs <= 0.0) return Bottleneck::None;
    const double frame = s.avg.frameMs;
    if (s.hasGpu && s.avg.gpuSceneMs > 0.6 * frame) return Bottleneck::Gpu;
    const double cpu = s.avg.logicMs + s.avg.sceneCpuMs + s.avg.uiMs;
    if (cpu > 0.6 * frame) return Bottleneck::Cpu;
    // The rest of the frame is spent waiting in present: the display (VSync) or, with no
    // GPU timer, a GPU that is still busy.
    if (frameLimited) return Bottleneck::VSync;
    return s.hasGpu ? Bottleneck::Cpu : Bottleneck::Gpu;
}

const char* bottleneckLabel(Bottleneck b) {
    switch (b) {
        case Bottleneck::Gpu: return text::tr("GPU-bound");
        case Bottleneck::Cpu: return text::tr("CPU-bound");
        case Bottleneck::VSync: return text::tr("Waiting for VSync / FPS cap");
        case Bottleneck::None: break;
    }
    return "-";
}

int vsyncSwapInterval(bool tearSupported) { return tearSupported ? -1 : 1; }

} // namespace snooker::app
