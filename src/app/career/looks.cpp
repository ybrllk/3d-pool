#include "app/career/looks.hpp"

namespace snooker::career {

const std::array<ClothLook, kLooks>& cloths() {
    using items::How;
    constexpr auto boss = [](int stage) { return items::Need{How::Boss, (stage + 1) * kRivalsPerStage - 1}; };
    static const std::array<ClothLook, kLooks> list{{
        {"green", "Tournament cloth", {0.0075f, 0.1500f, 0.0120f}, {24, 134, 40}, {}},
        {"harbour", "Harbour blue", {0.0080f, 0.0900f, 0.2300f}, {24, 104, 170}, boss(0)},
        {"wine", "Wine red", {0.0700f, 0.0050f, 0.0130f}, {108, 20, 36}, boss(1)},
        {"slate", "Slate grey", {0.0620f, 0.0700f, 0.0820f}, {92, 98, 108}, boss(2)},
        {"purple", "Champion's purple", {0.0420f, 0.0130f, 0.1000f}, {82, 38, 126}, boss(3)},
        {"olive", "Olive", {0.0850f, 0.0980f, 0.0180f}, {116, 122, 48}, {How::Chalk, 300}},
        {"sand", "Sand", {0.2700f, 0.1950f, 0.1000f}, {184, 160, 116}, {How::Chalk, 300}},
        {"copper", "Copper", {0.1900f, 0.0580f, 0.0150f}, {160, 90, 44}, {How::Chalk, 300}},
        {"midnight", "Midnight", {0.0050f, 0.0090f, 0.0360f}, {20, 28, 66}, {How::Gold, 20}, true},
    }};
    return list;
}

const ClothLook& clothFor(int look, TableKind table) {
    static const ClothLook blue = [] {
        ClothLook c = cloths()[0];
        c.linear = {0.0030f, 0.0980f, 0.2900f};
        c.swatch = {16, 104, 178};
        return c;
    }();
    static const ClothLook bright = [] { // Chinese pool is played on a yellower green than snooker
        ClothLook c = cloths()[0];
        c.linear = {0.0200f, 0.1500f, 0.0080f};
        c.swatch = {54, 150, 32};
        return c;
    }();
    if (look == 0 && table == TableKind::American) return blue;
    if (look == 0 && table == TableKind::Chinese) return bright;
    return cloths()[static_cast<std::size_t>(look)];
}

int lookIndex(std::string_view id) {
    for (int i = 0; i < kLooks; ++i)
        if (cloths()[static_cast<std::size_t>(i)].id == id) return i;
    return 0;
}

items::Thing clothThing(int look) { return {"cloth", cloths()[static_cast<std::size_t>(look)].id}; }

bool lookUnlocked(const items::Holdings& mine, int look) {
    return look >= 0 && look < kLooks && items::has(mine, cloths()[static_cast<std::size_t>(look)].need, clothThing(look));
}

int usableLook(const items::Holdings& mine, int look) { return lookUnlocked(mine, look) ? look : 0; }

std::string howToGetLook(const items::Holdings& mine, int look) {
    return items::howToGet(mine, cloths()[static_cast<std::size_t>(look)].need, clothThing(look));
}

} // namespace snooker::career
