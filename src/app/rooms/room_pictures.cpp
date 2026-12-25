#include "app/rooms/room_pictures.hpp"

#include <algorithm>
#include <chrono>

namespace snooker::rooms {

namespace {
bool here(const std::future<Picture>& p) { return p.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }
} // namespace

void Pictures::setHalf(bool half) {
    if (half == half_) return;
    half_ = half;
    for (Sheet& s : all_) {
        if (s.coming.valid()) dropped_.push_back(std::move(s.coming));
        s = {};
    }
}

void Pictures::later(Room room) {
    for (const Art art : artOf(room))
        if (std::find(waiting_.begin(), waiting_.end(), art) == waiting_.end()) waiting_.push_back(art);
}

void Pictures::poll() {
    std::erase_if(dropped_, here);
    bool busy = !dropped_.empty();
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
        s.coming = std::async(std::launch::async, [art, width = widthOf(art) / (half_ ? 2 : 1)] { return paint(art, width); });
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
