#include "app/rooms/room_pictures.hpp"

#include <algorithm>
#include <chrono>

namespace snooker::rooms {

namespace {
bool here(const std::future<Picture>& p) { return p.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
} // namespace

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
        s.coming = std::async(std::launch::async, [art] { return paint(art, widthOf(art)); });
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
