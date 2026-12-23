#pragma once
// Sends vibration to the controller in use. Windows only; elsewhere it does nothing.

#include "app/input/vibration.hpp"

#include <condition_variable>
#include <mutex>
#include <thread>

namespace snooker::input {

// On a thread of its own, since a pad can take a while to answer. The motors stop by themselves when the
// game has said nothing for a moment, so a stall never leaves a pad buzzing.
class PadMotor {
public:
    PadMotor() = default;
    ~PadMotor() { stop(); }
    PadMotor(const PadMotor&) = delete;
    PadMotor& operator=(const PadMotor&) = delete;

    void set(const PadRaw& pad, const Motors& m); // Every frame
    void stop();

private:
    void run();

    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    PadRaw pad_{};
    Motors want_{};
    unsigned long long said_ = 0;
    bool quit_ = false;
};

} // namespace snooker::input
