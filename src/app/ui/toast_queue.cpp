#include "app/ui/toast_queue.hpp"

#include <algorithm>

namespace snooker::ui {

void ToastQueue::push(const std::string& text, ToastKind kind, double life) {
    if (text.empty()) return;
    for (auto& t : toasts_) {
        if (t.text == text) {
            t.kind = kind;
            t.life = std::max(life, kFadeIn + kFadeOut);
            t.age = std::min(t.age, kFadeIn); // Stay fully visible, restart the timer
            return;
        }
    }
    toasts_.push_back({text, kind, 0.0, std::max(life, kFadeIn + kFadeOut)});
    // Drop the oldest beyond the visible limit
    while (toasts_.size() > kMaxVisible) toasts_.erase(toasts_.begin());
}

void ToastQueue::update(double dt) {
    for (auto& t : toasts_) t.age += std::max(dt, 0.0);
    toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [](const Toast& t) { return t.age >= t.life; }),
                  toasts_.end());
}

double ToastQueue::alpha(const Toast& t) {
    if (t.age < kFadeIn) return t.age / kFadeIn;
    const double remaining = t.life - t.age;
    if (remaining < kFadeOut) return std::max(0.0, remaining / kFadeOut);
    return 1.0;
}

double ToastQueue::slide(const Toast& t) {
    const double x = std::clamp(t.age / kFadeIn, 0.0, 1.0);
    return 1.0 - (1.0 - x) * (1.0 - x) * (1.0 - x); // ease-out cubic
}

} // namespace snooker::ui
