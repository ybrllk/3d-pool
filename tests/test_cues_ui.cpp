// The Cues screen: what it says of a cue, and where everything goes on every window.
#include <catch2/catch_test_macros.hpp>

#include "app/career/rivals.hpp"
#include "app/ui/cues_model.hpp"

using namespace snooker;
using namespace snooker::ui;
using cues::Type;

namespace {

bool apart(const UiRect& a, const UiRect& b) { return a.right() <= b.x || b.right() <= a.x || a.bottom() <= b.y || b.bottom() <= a.y; }

} // namespace

TEST_CASE("The Cues screen says what a cue is and how it is had", "[cues][ui]") {
    text::setLanguage(text::Language::English);
    career::Progress p{};
    const int house = 0, stain = cues::styleIndex("bluestain"), prize = cues::bossPrize(0);
    const auto view = [&](const cues::CueSet& used, int style, Type t) { return cuesView({p}, used, {style, t}); };

    CuesView v = view({0, 0, 0, 0}, house, Type::Break);
    CHECK(v.name == "House cue");
    CHECK(v.family.empty());
    CHECK(v.type == "Break cue");
    CHECK((v.owned && v.inUse && v.allInUse && v.how.empty()));

    v = view({0, 0, 0, 0}, prize, Type::Play); // Not won yet
    CHECK_FALSE((v.owned || v.inUse || v.allInUse));
    CHECK(v.how == "Beat The Landlord");
    CHECK_FALSE(v.sold);
    CHECK(v.type == "Playing cue");
    CHECK_FALSE(v.family.empty());
    // Chosen once and lost with the career file: what is in use is the house cue
    CHECK_FALSE(view({prize, prize, prize, prize}, prize, Type::Play).inUse);
    CHECK(view({prize, prize, prize, prize}, house, Type::Play).inUse);

    for (std::size_t i = 0; i <= 4; ++i) p.rivals[i].won = 1; // Up to the first boss
    v = view({prize, 0, 0, 0}, prize, Type::Play);
    CHECK((v.owned && v.inUse && !v.allInUse && v.how.empty()));
    v = view({prize, 0, 0, 0}, prize, Type::Jump);
    CHECK((v.owned && !v.inUse && !v.allInUse));
    CHECK(view({prize, prize, prize, prize}, prize, Type::Snooker).allInUse);

    items::Bought bought;
    CHECK(view({0, 0, 0, 0}, stain, Type::Snooker).sold); // Its button leads to the store
    CHECK(view({0, 0, 0, 0}, cues::styleIndex("ember"), Type::Play).sold);
    bought.add("cue:bluestain:snooker");
    CHECK_FALSE(cuesView({p, 0, &bought}, {}, {stain, Type::Snooker}).sold);
    v = view({0, 0, 0, 0}, stain, Type::Snooker);
    CHECK(v.type == "Snooker cue");
    CHECK(v.how == cues::howToGet({p}, stain, Type::Play));
    for (int i = 0; i < cues::kStyles; ++i) CHECK(view({0, 0, 0, 0}, i, Type::Jump).owned == view({0, 0, 0, 0}, i, Type::Jump).how.empty());

    CHECK(useAllFour({p}, {0, 0, 0, 0}, prize) == cues::CueSet{prize, prize, prize, prize});
    int notMine = -1;
    for (int i = 0; i < cues::kStyles; ++i)
        if (!cues::owned({p}, i, Type::Play)) notMine = i;
    REQUIRE(notMine > 0);
    CHECK(useAllFour({p}, {prize, 0, 0, prize}, notMine) == cues::CueSet{prize, 0, 0, prize});
}

TEST_CASE("The Cues screen fits every window", "[cues][ui]") {
    const std::array<std::array<float, 2>, 6> sizes{{{1024, 576}, {1280, 720}, {1600, 900}, {2560, 1080}, {3840, 2160}, {1024, 1200}}};
    for (const auto& [w, h] : sizes) {
        CAPTURE(w, h);
        const float s = uiScale(w, h);
        const CuesLayout l = cuesLayout(w, h, s, 0.0f);
        const auto inside = [&](const UiRect& r) { return r.w > 0.0f && r.h > 0.0f && r.x >= 0.0f && r.y >= 0.0f && r.right() <= w + 0.01f && r.bottom() <= h + 0.01f; };
        std::vector<UiRect> pieces{l.name, l.tryIt, l.use, l.useAll, l.home, l.prev, l.next};
        for (const UiRect& r : l.types) pieces.push_back(r);
        CHECK((inside(l.stage) && inside(l.bar)));
        CHECK(l.stage.h > h * 0.55f);
        CHECK(l.stage.bottom() <= l.bar.y + 0.01f);
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            CAPTURE(i);
            CHECK(inside(pieces[i]));
            for (std::size_t k = 0; k < i; ++k) CHECK(apart(pieces[i], pieces[k]));
        }
        REQUIRE(l.strip.size() == static_cast<std::size_t>(cues::kStyles));
        for (std::size_t i = 0; i < l.strip.size(); ++i) {
            CHECK((l.strip[i].y >= l.bar.y && l.strip[i].bottom() <= h));
            for (const UiRect& r : l.types) CHECK(apart(l.strip[i], r));
            CHECK(apart(l.strip[i], l.useAll));
            if (i > 0) CHECK(apart(l.strip[i], l.strip[i - 1]));
        }

        // From either end, each one comes wholly into view, and no further than it has to
        for (const float from : {0.0f, maxScroll(w, s)})
            for (int i = 0; i < cues::kStyles; ++i) {
                const float to = scrollTo(i, from, w, s);
                const UiRect r = cuesLayout(w, h, s, to).strip[static_cast<std::size_t>(i)];
                CHECK((r.x >= 0.0f && r.right() <= w));
                CHECK((to >= 0.0f && to <= maxScroll(w, s)));
                CHECK(scrollTo(i, to, w, s) == to);
            }
        CHECK(scrollTo(1, 0.0f, w, s) == 0.0f);
    }
}
