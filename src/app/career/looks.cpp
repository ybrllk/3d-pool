#include "app/career/looks.hpp"

namespace snooker::career {

const std::array<ClothLook, kLooks>& cloths() {
    static const std::array<ClothLook, kLooks> list{{
        {"Tournament green", {0.0050f, 0.1300f, 0.0460f}, {18, 128, 74}},
        {"Harbour blue", {0.0080f, 0.0900f, 0.2300f}, {24, 104, 170}},
        {"Wine red", {0.0700f, 0.0050f, 0.0130f}, {108, 20, 36}},
        {"Slate grey", {0.0620f, 0.0700f, 0.0820f}, {92, 98, 108}},
        {"Champion's purple", {0.0420f, 0.0130f, 0.1000f}, {82, 38, 126}},
    }};
    return list;
}

int lookBoss(int look) { return look <= 0 ? -1 : look * kRivalsPerStage - 1; }

bool lookUnlocked(const Progress& p, int look) {
    if (look < 0 || look >= kLooks) return false;
    return look == 0 || p.stageCleared(look - 1);
}

int usableLook(const Progress& p, int look) { return lookUnlocked(p, look) ? look : 0; }

} // namespace snooker::career
