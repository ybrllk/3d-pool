// How the people of a scene move, and how their words come.
#include "app/story/acting.hpp"
#include "app/story/stories.hpp"
#include "app/text/strings.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>

using namespace snooker;
using namespace snooker::story;

TEST_CASE("Story acting: a line is acted as it ends", "[story][acting]") {
    CHECK(mannerOf("What new owner?") == Manner::Asks);
    CHECK(mannerOf("Rack them!") == Manner::Calls);
    CHECK(mannerOf("I thought...") == Manner::Trails);
    CHECK(mannerOf("\"Is it you?\" ") == Manner::Asks);
    CHECK(mannerOf("Good night.") == Manner::Says);
    CHECK(mannerOf("") == Manner::Says);
}

TEST_CASE("Story acting: the words come letter by letter, in both languages, and all of them", "[story][acting]") {
    for (const std::string text : {std::string("What new owner? Did you sell the building?"), std::string("什么新老板？你把楼卖了吗？"), std::string("7 – 0"), std::string()}) {
        CAPTURE(text);
        Words w;
        w.begin(text);
        CHECK(w.done() == text.empty());
        CHECK(w.shown(text) == 0);
        std::size_t before = 0;
        double t = 0.0;
        for (; !w.done() && t < 10.0; t += 1.0 / 60.0) {
            w.update(1.0 / 60.0);
            const std::size_t now = w.shown(text);
            CHECK(now >= before);
            CHECK(now <= text.size());
            if (now < text.size()) CHECK((static_cast<unsigned char>(text[now]) & 0xC0) != 0x80); // Between two letters
            before = now;
        }
        CHECK(w.shown(text) == text.size());
        CHECK(t < 2.0);
        w.begin(text);
        w.finish();
        CHECK((w.done() && w.shown(text) == text.size()));
    }
}

TEST_CASE("Story acting: nothing said in the stories keeps the player waiting", "[story][acting]") {
    for (const Story& s : stories())
        for (const Chapter& c : s.chapters)
            for (const Line& l : c.scene)
                for (const std::string_view text : {text::kStrings[l.says.index()].english, text::kStrings[l.says.index()].chinese}) {
                    Words w;
                    w.begin(text);
                    w.update(6.5);
                    CAPTURE(std::string(text));
                    CHECK(w.done());
                }
}

TEST_CASE("Story acting: they move a little, never jump, and stand still when asked to", "[story][acting]") {
    for (const Manner m : {Manner::Says, Manner::Asks, Manner::Calls, Manner::Trails})
        for (const bool speaks : {true, false}) {
            Act a{.manner = m, .speaks = speaks, .saying = speaks, .front = speaks ? 1.0f : 0.0f, .clock = 3.0, .seed = 2};
            Pose last = poseOf(a);
            float moved = 0.0f;
            for (int i = 0; i < 480; ++i) {
                a.line += 1.0 / 120.0, a.clock += 1.0 / 120.0;
                const Pose p = poseOf(a);
                CHECK((std::abs(p.lift - last.lift) < 0.005f && std::abs(p.tilt - last.tilt) < 0.005f && std::abs(p.bow - last.bow) < 0.002f && std::abs(p.breath - last.breath) < 0.001f));
                CHECK((std::abs(p.tilt) < 0.12f && p.lift >= -1e-6f && p.lift < 0.04f && std::abs(p.bow) < 0.03f));
                moved += std::abs(p.tilt - last.tilt) + std::abs(p.breath - last.breath);
                last = p;
            }
            CHECK(moved > 0.02f);
            a.clock = 0.0;
            const Pose rest = poseOf(a);
            CHECK((rest.lift == 0.0f && rest.tilt == 0.0f && rest.bow == 0.0f && rest.breath == 0.0f));
        }
    CHECK(poseOf({.speaks = true, .front = 1.0f}).light > poseOf({.front = 0.0f}).light);
    CHECK((arrival(0.0) < 1e-5f && arrival(0.5) == 1.0f && arrival(9.0) == 1.0f));
}
