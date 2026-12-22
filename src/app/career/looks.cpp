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

const std::array<CueLook, kLooks>& cues() {
    static const std::array<CueLook, kLooks> list{{
        {"House cue", {226, 194, 146}, {24, 15, 11}, {214, 176, 98}, {18, 18, 20}},
        {"Harbour", {226, 194, 146}, {18, 52, 124}, {205, 205, 212}, {16, 20, 34}},
        {"Rosewood", {214, 172, 118}, {112, 22, 18}, {214, 176, 98}, {54, 12, 12}},
        {"Carbon", {40, 42, 46}, {28, 30, 34}, {238, 77, 24}, {12, 12, 14}},
        {"Champion's gold", {238, 232, 216}, {214, 176, 98}, {94, 42, 146}, {40, 18, 66}, true},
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
