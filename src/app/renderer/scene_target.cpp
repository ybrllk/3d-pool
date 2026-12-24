#include "app/renderer/scene_target.hpp"

#include <rlgl.h>

#include <algorithm>

// rlgl has no multisampled buffers or filtered copies; use raylib's GLAD entry points.
extern "C" {
typedef void (*PoolGlGenObjects)(int, unsigned int*);
typedef void (*PoolGlDeleteObjects)(int, const unsigned int*);
typedef void (*PoolGlBindObject)(unsigned int, unsigned int);
typedef void (*PoolGlGetIntegerv)(unsigned int, int*);
typedef void (*PoolGlRenderbufferStorageMultisample)(unsigned int, int, unsigned int, int, int);
typedef void (*PoolGlFramebufferRenderbuffer)(unsigned int, unsigned int, unsigned int, unsigned int);
typedef unsigned int (*PoolGlCheckFramebufferStatus)(unsigned int);
typedef unsigned int (*PoolGlGetError)(void);
typedef void (*PoolGlBlitFramebuffer)(int, int, int, int, int, int, int, int, unsigned int, unsigned int);
extern PoolGlGenObjects glad_glGenFramebuffers;
extern PoolGlGenObjects glad_glGenRenderbuffers;
extern PoolGlDeleteObjects glad_glDeleteFramebuffers;
extern PoolGlDeleteObjects glad_glDeleteRenderbuffers;
extern PoolGlBindObject glad_glBindFramebuffer;
extern PoolGlBindObject glad_glBindRenderbuffer;
extern PoolGlGetIntegerv glad_glGetIntegerv;
extern PoolGlRenderbufferStorageMultisample glad_glRenderbufferStorageMultisample;
extern PoolGlFramebufferRenderbuffer glad_glFramebufferRenderbuffer;
extern PoolGlCheckFramebufferStatus glad_glCheckFramebufferStatus;
extern PoolGlBlitFramebuffer glad_glBlitFramebuffer;
extern PoolGlGetError glad_glGetError;
}

namespace snooker::renderer {
namespace {
constexpr unsigned int kFramebuffer = 0x8D40, kReadFramebuffer = 0x8CA8, kDrawFramebuffer = 0x8CA9;
constexpr unsigned int kRenderbuffer = 0x8D41, kColorAttachment0 = 0x8CE0, kDepthAttachment = 0x8D00;
constexpr unsigned int kFramebufferComplete = 0x8CD5, kMaxSamples = 0x8D57;
constexpr unsigned int kRgba8 = 0x8058, kDepth24 = 0x81A6;
constexpr unsigned int kColorBufferBit = 0x4000, kNearest = 0x2600, kLinear = 0x2601;

bool functionsLoaded() {
    return glad_glGenFramebuffers && glad_glGenRenderbuffers && glad_glDeleteFramebuffers &&
           glad_glDeleteRenderbuffers && glad_glBindFramebuffer && glad_glBindRenderbuffer && glad_glGetIntegerv &&
           glad_glRenderbufferStorageMultisample && glad_glFramebufferRenderbuffer && glad_glCheckFramebufferStatus &&
           glad_glBlitFramebuffer;
}
} // namespace

unsigned int takeGlError() {
    if (!glad_glGetError) return 0;
    const unsigned int first = glad_glGetError();
    for (int i = 0; i < 16 && glad_glGetError() != 0; ++i) {}
    return first;
}

bool SceneTarget::init(int windowW, int windowH, const app::QualityPreset& preset) {
    shutdown();
    preset_ = preset;
    windowW_ = std::max(1, windowW);
    windowH_ = std::max(1, windowH);
    wanted_ = true;
    return create();
}

bool SceneTarget::create() {
    if (!functionsLoaded()) return false;
    size_ = app::sceneSize(preset_, windowW_, windowH_);
    int maxSamples = 0;
    glad_glGetIntegerv(kMaxSamples, &maxSamples);
    samples_ = std::min(preset_.samples, maxSamples);

    rlDrawRenderBatchActive();
    const auto attach = [&](unsigned int& id, unsigned int format, unsigned int point) {
        glad_glGenRenderbuffers(1, &id);
        glad_glBindRenderbuffer(kRenderbuffer, id);
        glad_glRenderbufferStorageMultisample(kRenderbuffer, samples_, format, size_.width, size_.height);
        glad_glFramebufferRenderbuffer(kFramebuffer, point, kRenderbuffer, id);
    };
    glad_glGenFramebuffers(1, &fbo_);
    glad_glBindFramebuffer(kFramebuffer, fbo_);
    attach(color_, kRgba8, kColorAttachment0);
    attach(depth_, kDepth24, kDepthAttachment);
    const bool ok = glad_glCheckFramebufferStatus(kFramebuffer) == kFramebufferComplete;
    glad_glBindRenderbuffer(kRenderbuffer, 0);
    glad_glBindFramebuffer(kFramebuffer, 0);
    if (!ok) {
        shutdown();
        wanted_ = true; // Try again at the next size
    }
    return ok;
}

void SceneTarget::shutdown() {
    if (fbo_ != 0) glad_glDeleteFramebuffers(1, &fbo_);
    if (color_ != 0) glad_glDeleteRenderbuffers(1, &color_);
    if (depth_ != 0) glad_glDeleteRenderbuffers(1, &depth_);
    fbo_ = color_ = depth_ = 0;
    size_ = {};
    samples_ = 0;
    wanted_ = false;
}

void SceneTarget::resize(int windowW, int windowH) {
    if (!wanted_ || (windowW == windowW_ && windowH == windowH_)) return;
    init(windowW, windowH, app::QualityPreset{preset_});
}

void SceneTarget::begin() {
    if (!ready()) return;
    rlDrawRenderBatchActive();
    glad_glBindFramebuffer(kFramebuffer, fbo_);
    rlViewport(0, 0, size_.width, size_.height);
}

void SceneTarget::present() {
    if (!ready()) return;
    rlDrawRenderBatchActive();
    glad_glBindFramebuffer(kReadFramebuffer, fbo_);
    glad_glBindFramebuffer(kDrawFramebuffer, 0);
    const bool sameSize = size_.width == windowW_ && size_.height == windowH_;
    glad_glBlitFramebuffer(0, 0, size_.width, size_.height, 0, 0, windowW_, windowH_, kColorBufferBit,
                           sameSize ? kNearest : kLinear);
    glad_glBindFramebuffer(kFramebuffer, 0);
    rlViewport(0, 0, windowW_, windowH_);
}

} // namespace snooker::renderer
