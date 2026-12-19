#include "app/renderer/gpu_timer.hpp"

#include <rlgl.h>

#include <cstdint>

// Raylib's bundled GLAD loader exposes the GL entry points as global function pointers.
extern "C" {
typedef const unsigned char* (*PoolGlGetString)(unsigned int);
typedef void (*PoolGlGenQueries)(int, unsigned int*);
typedef void (*PoolGlDeleteQueries)(int, const unsigned int*);
typedef void (*PoolGlBeginQuery)(unsigned int, unsigned int);
typedef void (*PoolGlEndQuery)(unsigned int);
typedef void (*PoolGlGetQueryObjectiv)(unsigned int, unsigned int, int*);
typedef void (*PoolGlGetQueryObjectui64v)(unsigned int, unsigned int, std::uint64_t*);
extern PoolGlGetString glad_glGetString;
extern PoolGlGenQueries glad_glGenQueries;
extern PoolGlDeleteQueries glad_glDeleteQueries;
extern PoolGlBeginQuery glad_glBeginQuery;
extern PoolGlEndQuery glad_glEndQuery;
extern PoolGlGetQueryObjectiv glad_glGetQueryObjectiv;
extern PoolGlGetQueryObjectui64v glad_glGetQueryObjectui64v;
}

namespace snooker::renderer {
namespace {
constexpr unsigned int kGlVendor = 0x1F00;
constexpr unsigned int kGlRenderer = 0x1F01;
constexpr unsigned int kGlTimeElapsed = 0x88BF;
constexpr unsigned int kGlQueryResult = 0x8866;
constexpr unsigned int kGlQueryResultAvailable = 0x8867;

std::string glString(unsigned int name) {
    if (!glad_glGetString) return {};
    const unsigned char* s = glad_glGetString(name);
    return s ? std::string(reinterpret_cast<const char*>(s)) : std::string();
}
} // namespace

void GpuTimer::init() {
    renderer_ = glString(kGlRenderer);
    vendor_ = glString(kGlVendor);
    ready_ = glad_glGenQueries && glad_glBeginQuery && glad_glEndQuery && glad_glGetQueryObjectiv &&
             glad_glGetQueryObjectui64v && glad_glDeleteQueries;
    if (ready_) glad_glGenQueries(kQueries, ids_.data());
    pending_.fill(false);
}

void GpuTimer::shutdown() {
    if (ready_) glad_glDeleteQueries(kQueries, ids_.data());
    ready_ = false;
}

void GpuTimer::begin() {
    if (!ready_ || active_) return;
    // Collect any finished results first (oldest slot is the one we are about to reuse).
    for (int i = 0; i < kQueries; ++i) {
        const int slot = (cursor_ + i) % kQueries;
        if (!pending_[static_cast<std::size_t>(slot)]) continue;
        int available = 0;
        glad_glGetQueryObjectiv(ids_[static_cast<std::size_t>(slot)], kGlQueryResultAvailable, &available);
        if (!available) continue;
        std::uint64_t ns = 0;
        glad_glGetQueryObjectui64v(ids_[static_cast<std::size_t>(slot)], kGlQueryResult, &ns);
        lastMs_ = static_cast<double>(ns) * 1e-6;
        pending_[static_cast<std::size_t>(slot)] = false;
    }
    if (pending_[static_cast<std::size_t>(cursor_)]) return; // Still in flight: skip this frame
    rlDrawRenderBatchActive();
    glad_glBeginQuery(kGlTimeElapsed, ids_[static_cast<std::size_t>(cursor_)]);
    active_ = true;
}

void GpuTimer::end() {
    if (!active_) return;
    rlDrawRenderBatchActive();
    glad_glEndQuery(kGlTimeElapsed);
    pending_[static_cast<std::size_t>(cursor_)] = true;
    cursor_ = (cursor_ + 1) % kQueries;
    active_ = false;
}

} // namespace snooker::renderer
