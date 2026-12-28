#include "app/update/updater.hpp"

#include "app/update/sha256.hpp"

#include <fstream>
#include <utility>

namespace snooker::update {

namespace fs = std::filesystem;

Updater::Updater(int mine, fs::path exe, std::unique_ptr<Web> web, std::unique_ptr<Pc> pc)
    : mine_(mine), exe_(std::move(exe)), web_(std::move(web)), pc_(std::move(pc)) {}

Updater::~Updater() {
    quit_ = true;
    if (thread_.joinable()) thread_.join();
}

void Updater::begin(std::function<void()> job) {
    if (thread_.joinable()) thread_.join(); // It is over: nothing begins while busy
    busy_ = true;
    thread_ = std::thread([this, job = std::move(job)] {
        job();
        busy_ = false;
    });
}

void Updater::set(Stage s) {
    const std::lock_guard lock(mutex_);
    stage_ = s;
}

Shown Updater::shown() const {
    const std::lock_guard lock(mutex_);
    return {stage_, newest_.number, newest_.size > 0 ? static_cast<float>(static_cast<double>(have_) / static_cast<double>(newest_.size)) : 0.0f};
}

void Updater::atHome(double now) {
    if (busy_) return;
    const Stage s = shown().stage;
    if (s == Stage::Loaded || s == Stage::Started) return;
    tidy(now);
    if (askNext_ >= 0.0 && now < askNext_) return;
    askNext_ = now + kAskAgainAfter;
    begin([this] { ask(); });
}

// The game before this one, once it has closed, and a download that was never finished
void Updater::tidy(double now) {
    if (tidied_ || now < tidyNext_) return;
    tidyNext_ = now + 2.0;
    const bool previous = pc_->remove(previousFile(exe_)), next = pc_->remove(nextFile(exe_));
    tidied_ = previous && next;
}

void Updater::ask() {
    std::string answer;
    const bool whole = web_->get("/version", 5.0, [&](const char* data, std::size_t size) {
        answer.append(data, size);
        return answer.size() <= kLongestAnswer && !quit_;
    });
    if (!whole) return;
    const auto r = parseRelease(answer);
    if (!r || r->number <= mine_) return;
    const std::lock_guard lock(mutex_);
    newest_ = *r;
    have_ = 0;
    stage_ = Stage::Offered;
}

void Updater::press() {
    if (busy_ || shown().stage != Stage::Offered) return;
    set(Stage::Loading);
    tidied_ = false; // Whatever may stay behind
    begin([this, r = newest_] { load(r); });
}

void Updater::load(const Release& r) {
    const fs::path file = nextFile(exe_);
    const bool good = loadInto(file, r);
    if (!good) pc_->remove(file);
    set(good ? Stage::Loaded : Stage::Failed);
}

bool Updater::loadInto(const fs::path& file, const Release& r) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    Sha256 hash;
    uint64_t have = 0;
    const bool whole = web_->get("/download/" + std::to_string(r.number), 0.0, [&](const char* data, std::size_t size) {
        if (quit_) return false;
        have += size;
        if (have > r.size) return false;
        hash.add(data, size);
        out.write(data, static_cast<std::streamsize>(size));
        const std::lock_guard lock(mutex_);
        have_ = have;
        return out.good();
    });
    out.close(); // A full disk shows up here
    return whole && !out.fail() && have == r.size && hash.hex() == r.sha256;
}

void Updater::goOn() {
    if (busy_ || shown().stage != Stage::Loaded) return;
    set(Stage::Starting);
    begin([this] { set(swapIn(*pc_, exe_) ? Stage::Started : Stage::Failed); });
}

} // namespace snooker::update
