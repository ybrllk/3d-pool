#pragma once

// The update button without its look: asks the site for a newer game, loads it beside this one, swaps the two and starts
// it. One thing at a time, on a thread of its own; the game never waits for it. Raylib-free and unit-tested.

#include "app/update/release.hpp"
#include "app/update/swap.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace snooker::update {

// The line to the site. On Windows: windows_update.cpp.
struct Web {
    virtual ~Web() = default;
    // The answer in pieces. False unless all of a good answer came;
    // `piece` saying false ends it. `seconds`: the longest wait for the whole of it; 0: only for each piece.
    virtual bool get(const std::string& path, double seconds, const std::function<bool(const char*, std::size_t)>& piece) = 0;
};

enum class Stage : uint8_t {
    None,     // Nothing to show
    Offered,
    Loading,
    Loaded,   // Waits for goOn(), so that a match begun in the meantime is not cut short
    Starting,
    Started,  // The new game is on the screen: this one closes
    Failed    // This one goes on; the site has the new one
};

struct Shown {
    Stage stage = Stage::None;
    int number = 0;    // Of the newer game
    float done = 0.0f; // Of the loading, 0 to 1
};

inline constexpr double kAskAgainAfter = 3600.0; // s

class Updater {
public:
    Updater(int mine, std::filesystem::path exe, std::unique_ptr<Web> web, std::unique_ptr<Pc> pc);
    ~Updater();
    Updater(const Updater&) = delete;
    Updater& operator=(const Updater&) = delete;

    void atHome(double now); // Every frame of the home screen
    void press();
    void goOn();
    Shown shown() const;
    bool busy() const { return busy_; }

private:
    void begin(std::function<void()> job);
    void ask();
    void load(const Release& r);
    bool loadInto(const std::filesystem::path& file, const Release& r);
    void tidy(double now);
    void set(Stage s);

    const int mine_;
    const std::filesystem::path exe_;
    std::unique_ptr<Web> web_;
    std::unique_ptr<Pc> pc_;

    mutable std::mutex mutex_; // For the three below
    Stage stage_ = Stage::None;
    Release newest_;
    uint64_t have_ = 0;

    double askNext_ = -1.0, tidyNext_ = -1.0;
    bool tidied_ = false;
    std::atomic<bool> busy_{false}, quit_{false};
    std::thread thread_;
};

} // namespace snooker::update
