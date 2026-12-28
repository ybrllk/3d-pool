// The update button's Windows half, against a small server in this program and a second copy of it.
#ifdef _WIN32

#include "app/update/windows_update.hpp"
#include "net/sockets.hpp"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

using namespace snooker;
using namespace snooker::update;
namespace fs = std::filesystem;

namespace {

void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// Answers every question with `reply`, then hangs up; with `hang` it says nothing for a while first
class Server {
public:
    explicit Server(std::string reply, int hangMs = 0) : reply_(std::move(reply)), hang_(hangMs), door_(net::Socket::listen(net::kThisPc, 0)), port_(door_.port()) {
        thread_ = std::thread([this] { run(); });
    }
    ~Server() {
        quit_ = true;
        thread_.join();
    }
    int port() const { return port_; }
    std::string asked; // Read it once the answer is in

private:
    void run() {
        while (!quit_) {
            net::Address from;
            net::Socket line = door_.accept(from);
            if (!line.valid()) {
                nap(2);
                continue;
            }
            std::string question;
            while (!quit_ && question.find("\r\n\r\n") == std::string::npos) {
                uint8_t b[2048];
                const int n = line.read(b, sizeof(b));
                if (n < 0) break;
                if (n == 0) nap(1);
                question.append(reinterpret_cast<const char*>(b), static_cast<std::size_t>(n));
            }
            asked = question;
            for (int i = 0; i < hang_ && !quit_; i += 10) nap(10);
            std::size_t at = 0;
            while (!quit_ && at < reply_.size()) {
                const int n = line.write(reinterpret_cast<const uint8_t*>(reply_.data()) + at, reply_.size() - at);
                if (n < 0) break;
                if (n == 0) nap(1);
                at += static_cast<std::size_t>(n);
            }
            nap(20);
        }
    }

    std::string reply_;
    int hang_;
    net::Socket door_;
    int port_;
    std::atomic<bool> quit_{false};
    std::thread thread_;
};

std::string http(const std::string& status, const std::string& body, std::size_t length) {
    return "HTTP/1.1 " + status + "\r\nContent-Length: " + std::to_string(length) + "\r\nConnection: close\r\n\r\n" + body;
}

std::optional<std::string> ask(const Server& s, double seconds = 5.0) {
    std::string body;
    const bool whole = windowsWeb("127.0.0.1", s.port(), false)->get("/version", seconds, [&](const char* d, std::size_t n) {
        body.append(d, n);
        return true;
    });
    return whole ? std::optional(body) : std::nullopt;
}

} // namespace

TEST_CASE("Windows update: a whole answer comes through, anything less does not", "[update][windows]") {
    std::string big;
    for (int i = 0; i < 400'000; ++i) big += static_cast<char>(i * 31 % 251);
    {
        Server s(http("200 OK", big, big.size()));
        CHECK(ask(s) == big);
        CHECK(s.asked.starts_with("GET /version HTTP/1.1"));
        CHECK(s.asked.find("Cookie") == std::string::npos);
    }
    CHECK_FALSE(ask(Server(http("404 Not Found", "{}", 2))));
    CHECK_FALSE(ask(Server(http("503 Service Unavailable", "{}", 2))));
    CHECK_FALSE(ask(Server(http("200 OK", big.substr(0, 150'000), big.size())))); // Cut off
    CHECK_FALSE(ask(Server("HTTP/1.1 302 Found\r\nLocation: http://127.0.0.1/other\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")));
}

TEST_CASE("Windows update: a site that is down or slow is given up in time", "[update][windows]") {
    auto start = std::chrono::steady_clock::now();
    const auto took = [&] { return std::chrono::steady_clock::now() - start; };
    {
        Server s(http("200 OK", "late", 4), 20'000);
        CHECK_FALSE(ask(s, 1.0));
        CHECK(took() < std::chrono::seconds(5));
    }
    start = std::chrono::steady_clock::now();
    int gone = 0;
    {
        net::Socket s = net::Socket::listen(net::kThisPc, 0);
        gone = s.port();
    }
    CHECK_FALSE(windowsWeb("127.0.0.1", gone, false)->get("/version", 1.0, [](const char*, std::size_t) { return true; }));
    CHECK(took() < std::chrono::seconds(5));
}

TEST_CASE("Windows update: files are renamed and removed, also with Chinese in the path", "[update][windows]") {
    const fs::path dir = fs::temp_directory_path() / fs::path(L"pool-\u5c0f\u660e-" + std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    const auto pc = windowsPc();
    std::ofstream(dir / "a", std::ios::binary) << "x";
    CHECK(pc->rename(dir / "a", dir / "b"));
    CHECK_FALSE(pc->rename(dir / "a", dir / "c"));
    CHECK(fs::exists(dir / "b"));
    std::ofstream(dir / "c", std::ios::binary) << "y";
    CHECK_FALSE(pc->rename(dir / "b", dir / "c")); // Never over another file
    CHECK(pc->remove(dir / "b"));
    CHECK(pc->remove(dir / "b"));
    fs::remove_all(dir);
}

// The second copy of this program runs this one alone (it is hidden, so nobody else does): by its environment, since the
// update starts the new game without any arguments.
int updateChild() {
    const char* role = std::getenv("POOL_UPDATE_TEST");
    if (!role) return -1;
    if (std::string(role) == "runs") {
        sayRunning();
        nap(200);
        return 0;
    }
    if (std::string(role) == "hangs") nap(30'000);
    return 3;
}

TEST_CASE("Windows update: the new game counts as started once it says so", "[update][windows]") {
    const fs::path me = ownExe();
    REQUIRE(fs::exists(me));
    const auto as = [&](const char* role, double seconds) {
        _putenv_s("POOL_UPDATE_TEST", role);
        const bool ok = windowsPc(seconds)->start(me);
        _putenv_s("POOL_UPDATE_TEST", "");
        return ok;
    };
    CHECK(as("runs", 30.0));
    CHECK_FALSE(as("ends", 30.0));
    const auto start = std::chrono::steady_clock::now();
    CHECK_FALSE(as("hangs", 1.0));
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(10));
    CHECK_FALSE(windowsPc()->start(me.parent_path() / "no such game.exe"));
    CHECK(std::getenv("POOL_UPDATE_EVENT") == nullptr);
}

namespace {
// Before Catch2 looks at anything
[[maybe_unused]] const bool kChild = [] {
    if (const int code = updateChild(); code >= 0) std::_Exit(code);
    return true;
}();
} // namespace

#endif
