#include "app/update/release.hpp"
#include "app/update/sha256.hpp"
#include "app/update/swap.hpp"
#include "app/update/updater.hpp"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>

using namespace snooker::update;
namespace fs = std::filesystem;

namespace {

const std::string kHash(64, 'a');

std::string answer(const std::string& number, const std::string& size, const std::string& hash) {
    return R"({"number":)" + number + R"(,"size":)" + size + R"(,"sha256":")" + hash + R"("})";
}

std::string hashOf(const std::string& bytes) {
    Sha256 h;
    h.add(bytes.data(), bytes.size());
    return h.hex();
}

} // namespace

TEST_CASE("Update: the site's answer is read only when it is whole and makes sense", "[update]") {
    const auto r = parseRelease(answer("12", "9876543", kHash));
    REQUIRE(r);
    CHECK(r->number == 12);
    CHECK(r->size == 9876543);
    CHECK(r->sha256 == kHash);
    CHECK(parseRelease("{ \"sha256\" : \"" + kHash + "\",\r\n \"more\":\"x\", \"size\" : 5 , \"number\": 3 }\n"));

    CHECK_FALSE(parseRelease(""));
    CHECK_FALSE(parseRelease("<html>Try again</html>"));
    CHECK_FALSE(parseRelease(answer("0", "5", kHash)));
    CHECK_FALSE(parseRelease(answer("-3", "5", kHash)));
    CHECK_FALSE(parseRelease(answer("1000000", "5", kHash)));
    CHECK_FALSE(parseRelease(answer("99999999999999999999", "5", kHash)));
    CHECK_FALSE(parseRelease(answer("12.5", "5", kHash)));
    CHECK_FALSE(parseRelease(answer("\"12\"", "5", kHash)));
    CHECK_FALSE(parseRelease(answer("12", "0", kHash)));
    CHECK_FALSE(parseRelease(answer("12", "300000001", kHash)));
    CHECK_FALSE(parseRelease(answer("12", "5", kHash.substr(1))));
    CHECK_FALSE(parseRelease(answer("12", "5", kHash + "a")));
    CHECK_FALSE(parseRelease(answer("12", "5", std::string(64, 'A'))));
    CHECK_FALSE(parseRelease(answer("12", "5", std::string(64, 'g'))));
    const std::string whole = answer("12", "5", kHash);
    for (std::size_t n = 0; n < whole.size(); ++n) CHECK_FALSE(parseRelease(whole.substr(0, n)));
    CHECK_FALSE(parseRelease(whole + std::string(1024, ' ')));
}

TEST_CASE("Update: SHA-256 agrees with its published examples", "[update]") {
    CHECK(hashOf("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hashOf("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(hashOf("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    const std::string million(1000000, 'a');
    CHECK(hashOf(million) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    Sha256 pieces;
    for (std::size_t at = 0, n = 1; at < million.size(); at += n, n = n * 7 % 193 + 1)
        pieces.add(million.data() + at, std::min(n, million.size() - at));
    CHECK(pieces.hex() == hashOf(million));
}

// ---- the swap ----

namespace {

struct Folder {
    fs::path dir, exe;
    Folder() {
        static std::atomic<int> n{0};
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        dir = fs::temp_directory_path() / ("pool-update-" + std::to_string(now) + "-" + std::to_string(++n));
        fs::create_directories(dir);
        exe = dir / "Black Eight (1).exe";
        write(exe, "old game");
    }
    ~Folder() {
        std::error_code ec;
        fs::permissions(dir, fs::perms::owner_all, ec);
        fs::remove_all(dir, ec);
    }
    static void write(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }
    static std::string read(const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    }
    int files() const { return static_cast<int>(std::distance(fs::directory_iterator(dir), fs::directory_iterator{})); }
};

// Real files; any one step can be made to fail
struct TestPc : Pc {
    int failRename = 0; // Counted from 1
    bool starts = true;
    int renames = 0, started = 0;
    std::atomic<int> removeFails{0};
    std::string ran; // What the file held that was started

    bool rename(const fs::path& from, const fs::path& to) override {
        if (++renames == failRename || fs::exists(to)) return false; // Windows never writes over the other
        std::error_code ec;
        fs::rename(from, to, ec);
        return !ec;
    }
    bool remove(const fs::path& p) override {
        if (removeFails > 0) {
            --removeFails;
            return false;
        }
        std::error_code ec;
        fs::remove(p, ec);
        return !fs::exists(p);
    }
    bool start(const fs::path& p) override {
        ++started;
        ran = Folder::read(p);
        return starts;
    }
};

} // namespace

TEST_CASE("Update: the new game takes the old one's name, and any step that fails leaves the old one", "[update]") {
    Folder f;
    TestPc pc;
    CHECK(nextFile(f.exe).filename() == "Black Eight (1).exe.next");
    CHECK(previousFile(f.exe).filename() == "Black Eight (1).exe.previous");
    Folder::write(nextFile(f.exe), "new game");

    SECTION("all well") {
        CHECK(swapIn(pc, f.exe));
        CHECK(pc.ran == "new game");
        CHECK(Folder::read(f.exe) == "new game");
        CHECK(Folder::read(previousFile(f.exe)) == "old game");
    }
    SECTION("one left from before is in the way") {
        Folder::write(previousFile(f.exe), "older game");
        CHECK(swapIn(pc, f.exe));
        CHECK(Folder::read(previousFile(f.exe)) == "old game");
    }
    const auto unchanged = [&] {
        CHECK(Folder::read(f.exe) == "old game");
        CHECK(f.files() == 1); // Nothing half done stays behind
    };
    SECTION("the old one cannot be moved aside") {
        pc.failRename = 1;
        CHECK_FALSE(swapIn(pc, f.exe));
        CHECK(pc.started == 0);
        unchanged();
    }
    SECTION("the new one cannot take its name") {
        pc.failRename = 2;
        CHECK_FALSE(swapIn(pc, f.exe));
        CHECK(pc.started == 0);
        unchanged();
    }
    SECTION("the new one does not start") {
        pc.starts = false;
        CHECK_FALSE(swapIn(pc, f.exe));
        unchanged();
    }
    SECTION("the downloaded file is gone") {
        fs::remove(nextFile(f.exe));
        CHECK_FALSE(swapIn(pc, f.exe));
        unchanged();
    }
}

// ---- the whole of it ----

namespace {

struct TestWeb : Web {
    std::mutex m;
    std::condition_variable cv;
    std::string version, file; // Bodies; an empty one: no answer
    bool held = false;         // Waits in the middle of whatever is asked
    std::size_t cut = 0;       // The file ends after so many bytes
    int asked = 0, waiting = 0;
    std::string path;

    void hold(bool on) {
        { const std::lock_guard lock(m); held = on; }
        cv.notify_all();
    }
    bool get(const std::string& p, double, const std::function<bool(const char*, std::size_t)>& piece) override {
        std::string body;
        {
            const std::lock_guard lock(m);
            ++asked;
            path = p;
            body = p == "/version" ? version : file;
        }
        if (body.empty()) return false;
        const bool whole = cut == 0 || p == "/version";
        if (!whole) body.resize(cut);
        const std::size_t half = body.size() / 2;
        if (!piece(body.data(), half)) return false;
        for (;;) {
            {
                std::unique_lock lock(m);
                if (!held) break;
                waiting = 1;
                cv.wait_for(lock, std::chrono::milliseconds(2));
            }
            if (!piece(body.data(), 0)) return false; // As a real line: asked again and again while nothing comes
        }
        return piece(body.data() + half, body.size() - half) && whole;
    }
};

struct Rig {
    Folder folder;
    TestWeb* web = nullptr;
    TestPc* pc = nullptr;
    std::unique_ptr<Updater> u;
    std::string newGame = std::string(100000, 'n') + "ew";

    explicit Rig(int newest = 13, int mine = 12) {
        auto w = std::make_unique<TestWeb>();
        auto p = std::make_unique<TestPc>();
        web = w.get();
        pc = p.get();
        offer(newest);
        web->file = newGame;
        u = std::make_unique<Updater>(mine, folder.exe, std::move(w), std::move(p));
    }
    void offer(int number) {
        const std::lock_guard lock(web->m);
        web->version = answer(std::to_string(number), std::to_string(newGame.size()), hashOf(newGame));
    }
    bool until(Stage s) const {
        for (int i = 0; i < 4000; ++i) {
            if (u->shown().stage == s) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }
    void settle() const { // Whatever was asked is over
        for (int i = 0; i < 4000 && u->busy(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        REQUIRE_FALSE(u->busy());
    }
    int asked() const {
        const std::lock_guard lock(web->m);
        return web->asked;
    }
};

} // namespace

TEST_CASE("Update: only a newer number is offered", "[update]") {
    {
        Rig r(13, 12);
        CHECK(r.u->shown().stage == Stage::None);
        r.u->atHome(0.0);
        REQUIRE(r.until(Stage::Offered));
        CHECK(r.u->shown().number == 13);
        CHECK(r.web->path == "/version");
    }
    for (const int newest : {12, 11}) {
        Rig r(newest, 12);
        r.u->atHome(0.0);
        r.settle();
        CHECK(r.u->shown().stage == Stage::None);
        r.u->press();
        CHECK(r.u->shown().stage == Stage::None);
    }
    for (const char* bad : {"", "Try again in a minute", "{\"number\":99}"}) {
        Rig r;
        r.web->version = bad;
        r.u->atHome(0.0);
        r.settle();
        CHECK(r.u->shown().stage == Stage::None);
    }
}

TEST_CASE("Update: the site is asked at the start, and again an hour later", "[update]") {
    Rig r(12, 12);
    r.u->atHome(5.0);
    r.settle();
    for (double t = 6.0; t < 3604.0; t += 100.0) r.u->atHome(t);
    r.settle();
    CHECK(r.asked() == 1);
    r.offer(14);
    r.u->atHome(3605.0);
    REQUIRE(r.until(Stage::Offered));
    CHECK(r.asked() == 2);
    r.offer(15); // Newer still, before the player has pressed it
    r.u->atHome(7300.0);
    r.settle();
    CHECK(r.u->shown().number == 15);
}

TEST_CASE("Update: a press loads the new game beside the old one, then it goes on", "[update]") {
    Rig r;
    r.u->atHome(0.0);
    REQUIRE(r.until(Stage::Offered));
    r.web->hold(true);
    r.u->press();
    for (int i = 0; i < 4000 && r.u->shown().done < 0.4f; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK(r.u->shown().stage == Stage::Loading);
    CHECK(r.u->shown().done >= 0.4f);
    CHECK(r.u->shown().done < 1.0f);
    CHECK(r.web->path == "/download/13"); // By its number: the file and its hash belong together
    r.u->press(); // Twice is once
    r.u->atHome(9000.0);
    CHECK(r.asked() == 2);
    r.web->hold(false);
    REQUIRE(r.until(Stage::Loaded));
    CHECK(Folder::read(nextFile(r.folder.exe)) == r.newGame);
    CHECK(Folder::read(r.folder.exe) == "old game");
    r.u->goOn();
    REQUIRE(r.until(Stage::Started));
    CHECK(r.pc->started == 1);
    CHECK(Folder::read(r.folder.exe) == r.newGame);
}

TEST_CASE("Update: a download that is not exactly right is thrown away", "[update]") {
    Rig r;
    SECTION("cut off") { r.web->cut = 70000; }
    SECTION("one byte wrong") { r.web->file[5000] = 'x'; }
    SECTION("too long") { r.web->file += "n"; }
    SECTION("too short, though it ended well") { r.web->file.pop_back(); }
    SECTION("no answer") { r.web->file.clear(); }
    r.u->atHome(0.0);
    REQUIRE(r.until(Stage::Offered));
    r.u->press();
    REQUIRE(r.until(Stage::Failed));
    CHECK(r.u->shown().number == 13);
    CHECK(r.folder.files() == 1);
    CHECK(Folder::read(r.folder.exe) == "old game");
    r.u->goOn();
    r.settle();
    CHECK(r.pc->started == 0);
}

TEST_CASE("Update: a folder that cannot be written keeps the old game", "[update]") {
    Rig r;
    fs::create_directories(nextFile(r.folder.exe) / "in the way");
    r.u->atHome(0.0);
    REQUIRE(r.until(Stage::Offered));
    r.u->press();
    REQUIRE(r.until(Stage::Failed));
    CHECK(Folder::read(r.folder.exe) == "old game");
}

TEST_CASE("Update: when the new game does not start, the old one is back and says so", "[update]") {
    Rig r;
    r.pc->starts = false;
    r.u->atHome(0.0);
    REQUIRE(r.until(Stage::Offered));
    r.u->press();
    REQUIRE(r.until(Stage::Loaded));
    r.u->goOn();
    REQUIRE(r.until(Stage::Failed));
    CHECK(Folder::read(r.folder.exe) == "old game");
    CHECK(r.folder.files() == 1);
}

TEST_CASE("Update: what the last one left behind goes, as soon as it can", "[update]") {
    Rig r(12, 12);
    Folder::write(previousFile(r.folder.exe), "older game");
    Folder::write(nextFile(r.folder.exe), "half a game");
    r.pc->removeFails = 3; // The old game is still closing
    for (double t = 0.0; t < 20.0; t += 0.5) {
        r.u->atHome(t);
        r.settle();
    }
    CHECK(r.folder.files() == 1);
}

TEST_CASE("Update: neither asking nor loading holds the game up, and closing it in the middle is fine", "[update]") {
    const auto start = std::chrono::steady_clock::now();
    {
        Rig r;
        r.web->hold(true);
        r.u->atHome(0.0); // Would hang here
        CHECK(r.u->shown().stage == Stage::None);
        r.web->hold(false);
        REQUIRE(r.until(Stage::Offered));
        r.web->hold(true);
        r.u->press();
        CHECK(r.u->shown().stage == Stage::Loading);
        r.u.reset(); // web and pc belong to it
        CHECK(r.folder.files() == 1);
    }
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(4));
}
