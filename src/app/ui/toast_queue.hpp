#pragma once

// Animated toast notifications (foul reasons, push-out offers, mode changes...).
// Pure timing / queue logic; the ImGui drawing lives in hud.cpp.

#include <cstdint>
#include <string>
#include <vector>

namespace snooker::ui {

enum class ToastKind : uint8_t { Info = 0, Success = 1, Warning = 2, Foul = 3, Moment = 4 };

struct Toast {
    std::string text;
    ToastKind kind = ToastKind::Info;
    double age = 0.0;
    double life = 3.0;
};

class ToastQueue {
public:
    static constexpr double kFadeIn = 0.18;
    static constexpr double kFadeOut = 0.45;
    static constexpr std::size_t kMaxVisible = 3;

    // Re-posting the text that is already showing refreshes it instead of stacking a copy.
    void push(const std::string& text, ToastKind kind = ToastKind::Info, double life = 3.0);
    void update(double dt);
    void clear() { toasts_.clear(); }

    const std::vector<Toast>& toasts() const { return toasts_; }
    // 0..1 opacity with eased fade-in / fade-out.
    static double alpha(const Toast& t);
    // 0..1 slide-in progress (eased) for the entry animation.
    static double slide(const Toast& t);

private:
    std::vector<Toast> toasts_;
};

} // namespace snooker::ui
