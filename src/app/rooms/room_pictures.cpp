#include "app/rooms/room_pictures.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace snooker::rooms {

namespace {
bool here(const std::future<Picture>& p) { return p.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
} // namespace

Picture evened(const Picture& p, bool around) {
    const auto side = [](int n) {
        int up = 1;
        while (up < n) up *= 2;
        return static_cast<float>(n) <= static_cast<float>(up / 2) * 1.2f ? up / 2 : up;
    };
    Picture out{side(p.w), side(p.h), {}};
    if (out.w == p.w && out.h == p.h) return p;
    struct Between {
        std::size_t a, b;
        float t; // From a to b
    };
    const auto along = [around](int to, int from) {
        std::vector<Between> v;
        const auto in = [&](int i) { return static_cast<std::size_t>(around ? (i + from) % from : std::clamp(i, 0, from - 1)); };
        for (int i = 0; i < to; ++i) {
            const float at = (static_cast<float>(i) + 0.5f) * static_cast<float>(from) / static_cast<float>(to) - 0.5f;
            const int a = static_cast<int>(std::floor(at));
            v.push_back({in(a), in(a + 1), at - static_cast<float>(a)});
        }
        return v;
    };
    const std::vector<Between> xs = along(out.w, p.w), ys = along(out.h, p.h);
    out.rgba.reserve(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 4);
    for (const Between& y : ys)
        for (const Between& x : xs) {
            float sum[3] = {}, alpha = 0.0f;
            const auto take = [&](std::size_t px, std::size_t py, float share) {
                const uint8_t* dot = &p.rgba[(py * static_cast<std::size_t>(p.w) + px) * 4];
                const float weight = share * static_cast<float>(dot[3]); // What is clear has no colour to give
                for (int c = 0; c < 3; ++c) sum[c] += weight * static_cast<float>(dot[c]);
                alpha += weight;
            };
            take(x.a, y.a, (1.0f - x.t) * (1.0f - y.t));
            take(x.b, y.a, x.t * (1.0f - y.t));
            take(x.a, y.b, (1.0f - x.t) * y.t);
            take(x.b, y.b, x.t * y.t);
            for (const float c : sum) out.rgba.push_back(static_cast<uint8_t>(alpha > 0.0f ? std::min(c / alpha + 0.5f, 255.0f) : 0.0f));
            out.rgba.push_back(static_cast<uint8_t>(std::min(alpha + 0.5f, 255.0f)));
        }
    return out;
}

Picture half(const Picture& p) {
    Picture out{std::max(1, p.w / 2), std::max(1, p.h / 2), {}};
    out.rgba.reserve(static_cast<std::size_t>(out.w) * static_cast<std::size_t>(out.h) * 4);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            unsigned sum[3] = {}, alpha = 0;
            for (int k = 0; k < 4; ++k) {
                const int px = std::min(2 * x + k % 2, p.w - 1), py = std::min(2 * y + k / 2, p.h - 1);
                const uint8_t* dot = &p.rgba[(static_cast<std::size_t>(py) * static_cast<std::size_t>(p.w) + static_cast<std::size_t>(px)) * 4];
                for (int c = 0; c < 3; ++c) sum[c] += unsigned{dot[c]} * dot[3]; // What is clear has no colour to give
                alpha += dot[3];
            }
            for (const unsigned c : sum) out.rgba.push_back(static_cast<uint8_t>(alpha ? (c + alpha / 2) / alpha : 0));
            out.rgba.push_back(static_cast<uint8_t>((alpha + 2) / 4));
        }
    return out;
}

void Pictures::later(Room room) {
    for (const Art art : artOf(room))
        if (std::find(waiting_.begin(), waiting_.end(), art) == waiting_.end()) waiting_.push_back(art);
}

void Pictures::poll() {
    bool busy = false;
    for (Sheet& s : all_) {
        if (s.coming.valid() && here(s.coming)) s.done = s.coming.get();
        busy = busy || s.coming.valid();
    }
    while (!busy && !waiting_.empty()) {
        const Art next = waiting_.front();
        waiting_.erase(waiting_.begin());
        busy = !at(next).done;
        start(next);
    }
}

void Pictures::now(Room room) {
    for (const Art art : artOf(room)) start(art);
}

void Pictures::start(Art art) {
    Sheet& s = at(art);
    if (!s.done && !s.coming.valid())
        s.coming = std::async(std::launch::async, [art] { return evened(paint(art, widthOf(art)), repeats(art)); });
}

const Picture& Pictures::get(Art art) {
    start(art);
    Sheet& s = at(art);
    if (!s.done) s.done = s.coming.get();
    return *s.done;
}

bool Pictures::ready(Room room) const {
    const auto all = artOf(room);
    return std::all_of(all.begin(), all.end(), [this](Art art) { return all_[static_cast<std::size_t>(art)].done.has_value(); });
}

} // namespace snooker::rooms
