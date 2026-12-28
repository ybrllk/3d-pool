#include "app/update/swap.hpp"

namespace snooker::update {

namespace fs = std::filesystem;

fs::path nextFile(const fs::path& exe) {
    fs::path p = exe;
    p += ".next";
    return p;
}

fs::path previousFile(const fs::path& exe) {
    fs::path p = exe;
    p += ".previous";
    return p;
}

bool swapIn(Pc& pc, const fs::path& exe) {
    const fs::path next = nextFile(exe), previous = previousFile(exe);
    std::error_code ec;
    if (fs::exists(next, ec) && pc.remove(previous) && pc.rename(exe, previous)) {
        if (pc.rename(next, exe)) {
            if (pc.start(exe)) return true;
            pc.rename(exe, next); // Works where deleting would not: a virus scanner may still be reading it
        }
        pc.rename(previous, exe);
    }
    pc.remove(next);
    return false;
}

} // namespace snooker::update
