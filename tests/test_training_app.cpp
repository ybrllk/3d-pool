// Training's half of the app: what is saved, the way through an exercise, the screen and its words.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "app/launch_options.hpp"
#include "app/settings_io.hpp"
#include "app/training/flow.hpp"
#include "app/training/progress.hpp"
#include "app/ui/hud_layout.hpp"
#include "app/ui/training_model.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <set>

using namespace snooker;
using namespace snooker::training;

namespace {

struct TempDir {
    std::filesystem::path path;
    explicit TempDir(const char* name) : path(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

void write(const std::filesystem::path& file, const std::string& text) {
    std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
}

// A drill played to `good` hits out of its tries, or a lesson done
Session played(int id, int good) {
    Session s(id);
    if (exercise(id).run) {
        for (int i = 0; i < good; ++i) s.shotDone(true, 1, i + 1 == exercise(id).most);
        if (!s.finished()) s.shotDone(false, 0, false);
        return s;
    }
    for (int i = 0; !s.finished(); ++i) s.shotDone(isLesson(id) || i < good, 1, false);
    return s;
}

// Plays the aimed shot and lets the balls settle
void shoot(MatchController& mc, const Vec2& at, double speed, double tipY = 0.0) {
    ShotInput s{};
    const Vec3 white = mc.table().cueBall().pos;
    s.aimYaw = std::atan2(at.x - white.x, -(at.z - white.z));
    s.cueSpeed = speed;
    s.tipOffsetY = tipY;
    s.elevationDeg = mc.geometry().computeMinCueElevationDeg(mc.table(), s.aimYaw);
    REQUIRE(mc.executeShot(s));
}

Flow::Event settle(Flow& flow, MatchController& mc) {
    for (int i = 0; i < 60 * 40; ++i) {
        mc.update(1.0 / 60.0);
        const auto e = flow.observe(mc, 1.0 / 60.0, false);
        if (e != Flow::Event::None) return e;
    }
    return Flow::Event::None;
}

} // namespace

TEST_CASE("Training file: what is saved comes back", "[training][progress]") {
    const TempDir dir("3dpool_training_roundtrip");
    const auto file = progressFile(dir.path);
    bool unreadable = true;
    CHECK(loadProgress(file, &unreadable) == Progress{});
    CHECK_FALSE(unreadable);
    Progress p;
    CHECK(record(p, played(2, 1)));
    CHECK_FALSE(record(p, played(2, 1))); // Done before
    CHECK(record(p, played(7, 4)));
    CHECK_FALSE(record(p, played(7, 3))); // The best one stays
    CHECK(p.bestOf(7) == 4);
    CHECK_FALSE(record(p, Session(8))); // Not finished
    CHECK(record(p, played(18, 6)));
    CHECK(p.lessonsDone() == 1);
    CHECK(p.stars() == 2 + 3);
    REQUIRE(saveProgress(p, file));
    CHECK(loadProgress(file, &unreadable) == p);
    CHECK_FALSE(unreadable);
}

TEST_CASE("Training file: a damaged one is refused, kept aside, and the backup used", "[training][progress]") {
    const TempDir dir("3dpool_training_damaged");
    const auto file = progressFile(dir.path);
    Progress first, second;
    record(first, played(0, 1));
    second = first;
    record(second, played(1, 1));
    REQUIRE(saveProgress(first, file));
    REQUIRE(saveProgress(second, file));
    const std::string good = serializeProgress(second);
    REQUIRE(parseProgress(good) == second);
    write(file, good.substr(0, good.size() - 6)); // Cut off
    CHECK(loadProgress(file) == first);
    const auto with = [&](const std::string& from, const std::string& to) {
        std::string t = good;
        t.replace(t.find(from), from.size(), to);
        return parseProgress(t).has_value();
    };
    CHECK_FALSE(with("version=1", "version=2"));
    CHECK_FALSE(with("\n7=0", "\n7=2"));
    CHECK_FALSE(with("\n12=0", "\n12=9"));
    CHECK_FALSE(with("\n12=0", "\n13=0"));
    CHECK_FALSE(with("\n12=0\n", "\n"));
    CHECK_FALSE(with("\n12=0", "\n12=-1"));
    write(file, "junk");
    write(file.string() + ".bak", "junk");
    bool unreadable = false;
    CHECK(loadProgress(file, &unreadable) == Progress{});
    CHECK(unreadable);
    CHECK(std::filesystem::exists(file.string() + ".damaged"));
}

TEST_CASE("A lesson: a miss puts the balls back, a good shot ends it", "[training][flow]") {
    MatchController mc;
    Flow flow(0);
    mc.startMatch(flow.match());
    flow.begun(mc);
    const Vec3 start = mc.table().cueBall().pos;
    CHECK_FALSE(flow.waiting());

    shoot(mc, flow.layout().aimAt + Vec2{0.6, 0.0}, 1.5);
    REQUIRE(settle(flow, mc) == Flow::Event::Judged);
    CHECK_FALSE(flow.good());
    CHECK(flow.waiting()); // Nothing may be played before the balls are back
    CHECK(flow.observe(mc, 10.0, true) == Flow::Event::None); // A replay holds it up
    CHECK(flow.observe(mc, 0.1, false) == Flow::Event::None);
    CHECK(flow.observe(mc, 10.0, false) == Flow::Event::SetUp);
    mc.startMatch(flow.match());
    flow.begun(mc);
    CHECK((mc.table().cueBall().pos - start).length() < 1e-9);
    CHECK_FALSE(flow.waiting());

    shoot(mc, flow.layout().aimAt, 1.8);
    REQUIRE(settle(flow, mc) == Flow::Event::Judged);
    CHECK(flow.good());
    CHECK(flow.session().finished());
    CHECK(flow.observe(mc, 10.0, false) == Flow::Event::Finished);
    CHECK(flow.observe(mc, 10.0, false) == Flow::Event::None); // Told once
    CHECK(flow.waiting());
}

TEST_CASE("A drill: five tries, whatever the rules say in between", "[training][flow]") {
    MatchController mc;
    Flow flow(7);
    for (int i = 0; i < kTries; ++i) {
        CAPTURE(i);
        mc.startMatch(flow.match());
        flow.begun(mc);
        REQUIRE(mc.phase() == TurnPhase::Aiming);
        // Good ones, except the second, which hits nothing: a foul
        shoot(mc, flow.layout().aimAt + Vec2{i == 1 ? 0.5 : 0.0, 0.0}, 1.8, -0.1);
        REQUIRE(settle(flow, mc) == Flow::Event::Judged);
        CHECK(flow.good() == (i != 1));
        const ui::TrainingCard c = ui::trainingCard(flow, {});
        REQUIRE(c.tries.size() == static_cast<std::size_t>(kTries));
        CHECK(c.tries[static_cast<std::size_t>(i)] == (i == 1 ? ui::TrainingCard::Dot::Miss : ui::TrainingCard::Dot::Good));
        CHECK(flow.observe(mc, 10.0, false) == (i + 1 < kTries ? Flow::Event::SetUp : Flow::Event::Finished));
    }
    CHECK(flow.session().score() == 4);
}

TEST_CASE("Training screen: everything fits at every window size", "[training][ui]") {
    for (const auto& [w, h] : {std::pair{1024.0f, 768.0f}, {1280.0f, 720.0f}, {1600.0f, 900.0f}, {1920.0f, 1080.0f}, {2560.0f, 1080.0f}, {3840.0f, 2160.0f}}) {
        CAPTURE(w, h);
        const float s = ui::uiScale(w, h);
        const ui::TrainingLayout l = ui::trainingLayout(w, h, s);
        for (std::size_t i = 0; i < l.lessons.size(); ++i) {
            CHECK(l.lessons[i].h >= 56.0f * s);
            CHECK(l.lessons[i].w >= 240.0f * s);
            CHECK(l.lessons[i].right() < l.side.right());
            CHECK(l.lessons[i].bottom() < (i + 1 < l.lessons.size() ? l.lessons[i + 1].y : h));
        }
        CHECK(l.ball >= 36.0f * s);
        for (std::size_t i = 0; i < l.drills.size(); ++i) {
            CHECK(l.drills[i].x >= l.side.right());
            CHECK(l.drills[i].right() <= w);
            CHECK(l.drills[i].bottom() <= (i < 6 ? l.groups[2].y : l.bar.y));
            CHECK(l.drills[i].w >= l.ball * 2.0f);
            CHECK(l.groups[i / 3].bottom() <= l.drills[i].y + 8.0f * s);
        }
        CHECK(l.bar.bottom() == Catch::Approx(h));
        CHECK(l.about.w >= 250.0f * s);
        CHECK(l.about.right() < l.start.x);
        CHECK(l.start.right() < w);
    }
}

TEST_CASE("Training screen: every exercise can be reached without a mouse", "[training][ui][pad]") {
    std::set<int> seen{0}, edge{0};
    while (!edge.empty()) {
        std::set<int> next;
        for (const int id : edge)
            for (const auto& [r, d] : std::initializer_list<std::pair<int, int>>{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                const int to = ui::stepTraining(id, r, d);
                REQUIRE((to >= 0 && to < kExercises));
                if (seen.insert(to).second) next.insert(to);
            }
        edge = next;
    }
    CHECK(seen.size() == static_cast<std::size_t>(kExercises));
    CHECK(ui::stepTraining(0, 1, 0) == 7);
    CHECK(ui::stepTraining(6, 1, 0) == 13);
    CHECK(isLesson(ui::stepTraining(7, -1, 0)));
    CHECK(ui::stepTraining(9, 0, 1) == 15);

    Progress p;
    CHECK(ui::trainingOpensAt(p) == 0);
    for (int id = 0; id < kLessons; ++id) record(p, played(id, 1));
    CHECK(ui::trainingOpensAt(p) == 7);
    record(p, played(7, 5));
    CHECK(ui::trainingOpensAt(p) == 8);
    CHECK(ui::nextExercise(5) == 6);
    CHECK(ui::nextExercise(6) == -1); // The drills are a choice of their own
    CHECK(ui::nextExercise(kExercises - 1) == -1);
}

TEST_CASE("Training: the words", "[training][ui]") {
    for (int id = 0; id < kExercises; ++id) {
        CAPTURE(id);
        CHECK(std::string(ui::exerciseName(id)).size() > 3);
        CHECK(ui::exerciseText(id).find('{') == std::string::npos);
    }
    CHECK(ui::exerciseText(6).find("Up key") != std::string::npos);
    CHECK(ui::exerciseText(6, input::PadStyle::Xbox).find("key") == std::string::npos);
    CHECK(ui::exerciseText(15).find("all 5 balls") != std::string::npos);
    CHECK(ui::bestText(11, 0).empty());
    CHECK(ui::bestText(11, 4) == "Best: 4 of 5");
    CHECK(ui::bestText(17, 9) == "Best run 9");

    CHECK(ui::resultScore({11, 4, 4, true}) == "4 of 5");
    CHECK(ui::resultLine({11, 4, 4, true}) == "New best. 1 more for the next star.");
    CHECK(ui::resultLine({11, 2, 5, false}) == "Best: 5 of 5. All three stars.");
    CHECK(ui::resultLine({11, 0, 0, false}) == "2 more for the next star.");
    CHECK(ui::resultLine({6, 1, 0, true}) != ui::resultLine({5, 1, 0, true})); // The last lesson leads to the drills

    CHECK(ui::trainingCard(Flow(2), {}).counter == "Lesson 3 of 7");
    CHECK(ui::trainingCard(Flow(2), {}).tip.has_value());
    CHECK_FALSE(ui::trainingCard(Flow(0), {}).tip.has_value());
    CHECK(ui::trainingCard(Flow(15), {}).run == "0 of 5");
    CHECK(ui::trainingCard(Flow(18), {}).snooker);
}

TEST_CASE("Training: command line and the home screen's card", "[training][settings]") {
    const auto parse = [](std::initializer_list<const char*> args, app::LaunchOptions& o) {
        std::vector<const char*> v{"3d-pool"};
        v.insert(v.end(), args.begin(), args.end());
        return app::parseLaunchOptions(static_cast<int>(v.size()), const_cast<char**>(v.data()), o);
    };
    app::LaunchOptions o;
    CHECK(o.exercise == -1);
    CHECK(parse({"--exercise", "Lesson3", "--training-file", "t.ini", "--overlay", "training"}, o).empty());
    CHECK(o.exercise == 2);
    CHECK(o.trainingPath == "t.ini");
    CHECK(parse({"--exercise", "drill12"}, o).empty());
    CHECK(o.exercise == 18);
    for (const char* bad : {"lesson0", "lesson8", "drill13", "drill", "lessonx", "5"}) CHECK_FALSE(parse({"--exercise", bad}, o).empty());

    app::AppSettings s{};
    CHECK_FALSE(s.trainingOffered); // Shown until it has had its answer
    s.trainingOffered = true;
    CHECK(app::parseSettings(app::serializeSettings(s)).trainingOffered);
}
